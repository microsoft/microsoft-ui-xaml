// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Private.Controls;
using Windows.Foundation;
using Windows.Foundation.Collections;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class SwipeControlCoverageTests : ApiTestBase
    {
        // A SwipeControl template that has every part the control requires but omits the optional
        // SwipeContentRoot / SwipeContentStackPanel parts, which the control must then create itself.
        private const string TemplateWithoutSwipeContentParts =
            "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                             "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='SwipeControl'>" +
                "<Grid x:Name='RootGrid'>" +
                    "<Grid x:Name='ContentRoot'>" +
                        "<ContentPresenter Content='{TemplateBinding Content}'/>" +
                        "<Grid x:Name='InputEater'/>" +
                    "</Grid>" +
                "</Grid>" +
            "</ControlTemplate>";

        [TestMethod]
        [TestProperty("Description", "SwipeItems insert/replace/remove/search operations keep the expected order, reject out-of-range indices without side effects, and raise one VectorChanged per successful change.")]
        public void SwipeItemsListOperationsUpdateContentsAndNotify()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new SwipeItems();
                var a = new SwipeItem { Text = "A" };
                var b = new SwipeItem { Text = "B" };
                var c = new SwipeItem { Text = "C" };
                var d = new SwipeItem { Text = "D" };
                var e = new SwipeItem { Text = "E" };

                using (var recorder = new VectorChangedRecorder(items))
                {
                    items.Add(b);
                    items.Insert(0, a);
                    items.Insert(2, d); // index == Count appends
                    items.Insert(2, c); // middle insertion shifts D right
                    VerifyItemTexts(items, "A", "B", "C", "D");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4);

                    Verify.Throws<ArgumentOutOfRangeException>(() => items.Insert(5, e), "Insert past Count must be rejected.");
                    VerifyItemTexts(items, "A", "B", "C", "D");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4);

                    Verify.AreEqual(0, items.IndexOf(a), "IndexOf first item");
                    Verify.AreEqual(2, items.IndexOf(c), "IndexOf middle item");
                    Verify.AreEqual(3, items.IndexOf(d), "IndexOf last item");
                    Verify.AreEqual(-1, items.IndexOf(e), "IndexOf absent item");
                    Verify.IsTrue(items.Contains(b), "Contains present item");
                    Verify.IsFalse(items.Contains(e), "Contains absent item");

                    Verify.Throws<ArgumentOutOfRangeException>(() => { _ = items[4]; }, "Reading at Count must be rejected.");

                    items[1] = e;
                    VerifyItemTexts(items, "A", "E", "C", "D");
                    Verify.AreEqual(-1, items.IndexOf(b), "Replaced item is no longer in the collection.");
                    Verify.AreEqual(1, items.IndexOf(e), "Replacement item takes the replaced index.");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4);

                    Verify.Throws<ArgumentOutOfRangeException>(() => { items[4] = b; }, "Writing at Count must be rejected.");
                    VerifyItemTexts(items, "A", "E", "C", "D");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4);

                    items.RemoveAt(0);
                    VerifyItemTexts(items, "E", "C", "D");
                    items.RemoveAt(2);
                    VerifyItemTexts(items, "E", "C");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4, 3, 2);

                    Verify.Throws<ArgumentOutOfRangeException>(() => items.RemoveAt(2), "Removing at Count must be rejected.");
                    VerifyItemTexts(items, "E", "C");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4, 3, 2);

                    Verify.IsTrue(items.Remove(c), "Remove of a present item reports success.");
                    VerifyItemTexts(items, "E");
                    Verify.IsFalse(items.Remove(c), "Remove of an absent item reports failure.");
                    VerifyItemTexts(items, "E");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4, 3, 2, 1);

                    items.Clear();
                    VerifyItemTexts(items);
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4, 3, 2, 1, 0);

                    recorder.Detach();
                    items.Add(a);
                    VerifyItemTexts(items, "A");
                    recorder.VerifyCountsSeenByHandler(1, 2, 3, 4, 4, 3, 2, 1, 0);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Contains, IndexOf and Remove on an empty SwipeItems report that the item isn't there instead of failing, so an app can add an item only if it is missing.")]
        public void SwipeItemsSearchAndRemoveWorkOnEmptyCollection()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new SwipeItems();
                var a = new SwipeItem { Text = "A" };
                var b = new SwipeItem { Text = "B" };

                using (var recorder = new VectorChangedRecorder(items))
                {
                    VerifyDoesNotThrow(() => Verify.IsFalse(items.Contains(a), "Contains on a new SwipeItems"),
                        "Contains on an empty SwipeItems must not throw.");
                    VerifyDoesNotThrow(() => Verify.AreEqual(-1, items.IndexOf(a), "IndexOf on a new SwipeItems"),
                        "IndexOf on an empty SwipeItems must not throw.");
                    VerifyDoesNotThrow(() => Verify.IsFalse(items.Remove(a), "Remove on a new SwipeItems"),
                        "Remove on an empty SwipeItems must not throw.");
                    VerifyDoesNotThrow(() => Verify.IsFalse(items.Contains(null), "Contains null on a new SwipeItems"),
                        "Contains null on an empty SwipeItems must not throw.");
                    recorder.VerifyCountsSeenByHandler();

                    VerifyDoesNotThrow(() =>
                    {
                        if (!items.Contains(a))
                        {
                            items.Add(a);
                        }
                        VerifyItemTexts(items, "A");
                        recorder.VerifyCountsSeenByHandler(1);
                    }, "Adding the first item only if it is missing must not throw.");

                    VerifyDoesNotThrow(() =>
                    {
                        Verify.IsTrue(items.Contains(a), "Contains present item");
                        Verify.AreEqual(0, items.IndexOf(a), "IndexOf present item");
                        Verify.IsFalse(items.Contains(b), "Contains absent item");
                        Verify.AreEqual(-1, items.IndexOf(b), "IndexOf absent item");
                        Verify.IsFalse(items.Remove(b), "Remove absent item");
                        Verify.IsTrue(items.Remove(a), "Remove present item");

                        Verify.IsFalse(items.Contains(a), "Contains after the last item was removed");
                        Verify.AreEqual(-1, items.IndexOf(a), "IndexOf after the last item was removed");
                        Verify.IsFalse(items.Remove(a), "Remove after the last item was removed");
                        VerifyItemTexts(items);
                        recorder.VerifyCountsSeenByHandler(1, 0);
                    }, "Searching a SwipeItems that was emptied again must not throw.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "SwipeItems in Execute mode hold at most one item: insertion into a full collection and switching a multi-item collection to Execute are rejected, while replacing the single item is allowed.")]
        public void SwipeItemsExecuteModeAllowsOnlyOneItem()
        {
            RunOnUIThread.Execute(() =>
            {
                var single = new SwipeItems { new SwipeItem { Text = "Only" } };
                single.Mode = SwipeMode.Execute;
                Verify.AreEqual(SwipeMode.Execute, single.Mode, "A one-item collection can switch to Execute.");
                VerifyItemTexts(single, "Only");

                var items = new SwipeItems();
                using (var recorder = new VectorChangedRecorder(items))
                {
                    items.Mode = SwipeMode.Execute;
                    Verify.AreEqual(SwipeMode.Execute, items.Mode, "An empty collection can switch to Execute.");
                    recorder.VerifyCountsSeenByHandler();

                    items.Insert(0, new SwipeItem { Text = "A" });
                    VerifyItemTexts(items, "A");
                    recorder.VerifyCountsSeenByHandler(1);

                    Verify.Throws<ArgumentException>(() => items.Insert(0, new SwipeItem { Text = "B" }), "Insert before the only Execute item must be rejected.");
                    Verify.Throws<ArgumentException>(() => items.Insert(1, new SwipeItem { Text = "B" }), "Insert after the only Execute item must be rejected.");
                    VerifyItemTexts(items, "A");
                    recorder.VerifyCountsSeenByHandler(1);

                    items[0] = new SwipeItem { Text = "B" };
                    VerifyItemTexts(items, "B");
                    recorder.VerifyCountsSeenByHandler(1, 1);

                    items.RemoveAt(0);
                    items.Insert(0, new SwipeItem { Text = "C" });
                    VerifyItemTexts(items, "C");
                    recorder.VerifyCountsSeenByHandler(1, 1, 0, 1);

                    items.Mode = SwipeMode.Reveal;
                    items.Insert(1, new SwipeItem { Text = "D" });
                    VerifyItemTexts(items, "C", "D");
                    recorder.VerifyCountsSeenByHandler(1, 1, 0, 1, 2);

                    Verify.Throws<ArgumentException>(() => { items.Mode = SwipeMode.Execute; }, "Switching a two-item collection to Execute must be rejected.");
                    VerifyItemTexts(items, "C", "D");
                    recorder.VerifyCountsSeenByHandler(1, 1, 0, 1, 2);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "On a loaded vertical SwipeControl, LeftItems/RightItems change tracking follows the assigned collection: a collection that was replaced or set to null no longer affects the control.")]
        public void ReplacingHorizontalItemsOnLoadedVerticalControlMovesChangeTracking()
        {
            var swipeControl = LoadSwipeControl(isHorizontal: false);

            RunOnUIThread.Execute(() =>
            {
                VerifySwipeContentOrientation(swipeControl, Orientation.Vertical);

                VerifyItemsTrackingFollowsAssignments(
                    new ItemsSide("LeftItems", () => swipeControl.LeftItems, value => swipeControl.LeftItems = value),
                    new ItemsSide("RightItems", () => swipeControl.RightItems, value => swipeControl.RightItems = value));

                VerifyItemTexts(swipeControl.TopItems, "Top");
                VerifySwipeContentOrientation(swipeControl, Orientation.Vertical);
                VerifyClosedAndIdle(swipeControl);
            });
        }

        [TestMethod]
        [TestProperty("Description", "On a loaded horizontal SwipeControl, TopItems/BottomItems change tracking follows the assigned collection: a collection that was replaced or set to null no longer affects the control.")]
        public void ReplacingVerticalItemsOnLoadedHorizontalControlMovesChangeTracking()
        {
            var swipeControl = LoadSwipeControl(isHorizontal: true);

            RunOnUIThread.Execute(() =>
            {
                VerifySwipeContentOrientation(swipeControl, Orientation.Horizontal);

                VerifyItemsTrackingFollowsAssignments(
                    new ItemsSide("TopItems", () => swipeControl.TopItems, value => swipeControl.TopItems = value),
                    new ItemsSide("BottomItems", () => swipeControl.BottomItems, value => swipeControl.BottomItems = value));

                VerifyItemTexts(swipeControl.LeftItems, "Left");
                VerifySwipeContentOrientation(swipeControl, Orientation.Horizontal);
                VerifyClosedAndIdle(swipeControl);
            });
        }

        [TestMethod]
        [TestProperty("Description", "A SwipeControl template without SwipeContentRoot/SwipeContentStackPanel gets both parts generated behind the content, oriented by the control's items.")]
        public void TemplateWithoutSwipeContentPartsGetsGeneratedParts()
        {
            SwipeControl horizontal = null;
            SwipeControl vertical = null;

            using (var loaded = new CountdownEvent(2))
            {
                RoutedEventHandler onLoaded = (sender, args) => loaded.Signal();
                RunOnUIThread.Execute(() =>
                {
                    var template = (ControlTemplate)XamlReader.Load(TemplateWithoutSwipeContentParts);
                    // Items are assigned before Template: the orientation is only decided when the template is applied
                    // (see the SwipeControl product concern about vertical items assigned after a Template value).
                    horizontal = new SwipeControl
                    {
                        LeftItems = new SwipeItems { new SwipeItem { Text = "Left" } },
                        Content = "Horizontal content",
                        Template = template
                    };
                    vertical = new SwipeControl
                    {
                        TopItems = new SwipeItems { new SwipeItem { Text = "Top" } },
                        Content = "Vertical content",
                        Template = template
                    };
                    horizontal.Loaded += onLoaded;
                    vertical.Loaded += onLoaded;

                    var panel = new StackPanel();
                    panel.Children.Add(horizontal);
                    panel.Children.Add(vertical);
                    Content = panel;
                    Content.UpdateLayout();
                });
                try
                {
                    Verify.IsTrue(loaded.Wait(DefaultWaitTimeInMS), "Waiting for both SwipeControls to load");
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        horizontal.Loaded -= onLoaded;
                        vertical.Loaded -= onLoaded;
                    });
                }
            }
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyGeneratedSwipeContentParts(horizontal, Orientation.Horizontal, "Horizontal content");
                VerifyGeneratedSwipeContentParts(vertical, Orientation.Vertical, "Vertical content");
                VerifyClosedAndIdle(horizontal);
                VerifyClosedAndIdle(vertical);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Re-applying a different template to a loaded SwipeControl rebinds the control to the new template's parts and keeps its orientation rules.")]
        public void ReapplyingTemplateOnLoadedControlRebindsTemplateParts()
        {
            var swipeControl = LoadSwipeControl(isHorizontal: true);
            Grid originalRoot = null;
            StackPanel originalStackPanel = null;

            RunOnUIThread.Execute(() =>
            {
                originalRoot = VisualTreeHelper.GetChild(swipeControl, 0) as Grid;
                Verify.IsNotNull(originalRoot, "Default template root");
                originalStackPanel = originalRoot.FindVisualChildByName("SwipeContentStackPanel") as StackPanel;
                Verify.IsNotNull(originalStackPanel, "Default template SwipeContentStackPanel");

                swipeControl.Template = (ControlTemplate)XamlReader.Load(TemplateWithoutSwipeContentParts);
                Content.UpdateLayout();

                var newRoot = VisualTreeHelper.GetChild(swipeControl, 0) as Grid;
                Verify.IsNotNull(newRoot, "New template root");
                Verify.IsFalse(ReferenceEquals(originalRoot, newRoot), "The control must use the new template's root.");
                VerifyGeneratedSwipeContentParts(swipeControl, Orientation.Horizontal, "Left content");

                var newStackPanel = swipeControl.FindVisualChildByName("SwipeContentStackPanel");
                Verify.IsFalse(ReferenceEquals(originalStackPanel, newStackPanel), "The old template's SwipeContentStackPanel must not be reused.");
                Verify.IsNull(originalStackPanel.FindVisualParentByType<SwipeControl>(), "The old template's parts must be detached from the control.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyItemTexts(swipeControl.LeftItems, "Left");
                VerifyClosedAndIdle(swipeControl);

                // The re-applied template keeps the control horizontal, so vertical items are still rejected.
                var topItems = new SwipeItems();
                swipeControl.TopItems = topItems;
                Verify.Throws<ArgumentException>(() => topItems.Add(new SwipeItem { Text = "Top" }), "A horizontal control must reject vertical items after its template is re-applied.");
                swipeControl.TopItems = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "The orientation decided when the template is applied stays fixed: after all items of that orientation are removed, a loaded SwipeControl still rejects items of the other orientation and still accepts items of its own orientation.")]
        public void OrientationOfLoadedControlStaysFixedAfterItsItemsAreRemoved()
        {
            var horizontal = LoadSwipeControl(isHorizontal: true);

            RunOnUIThread.Execute(() =>
            {
                VerifySwipeContentOrientation(horizontal, Orientation.Horizontal);

                VerifyOrientationStaysFixedAfterItemsAreRemoved(
                    new ItemsSide("LeftItems", () => horizontal.LeftItems, value => horizontal.LeftItems = value),
                    new ItemsSide("TopItems", () => horizontal.TopItems, value => horizontal.TopItems = value));

                Verify.IsNull(horizontal.TopItems, "TopItems after the rejected collection is removed");
                Verify.IsNull(horizontal.BottomItems, "BottomItems are never assigned");
                Verify.IsNull(horizontal.RightItems, "RightItems are never assigned");
                VerifySwipeContentOrientation(horizontal, Orientation.Horizontal);
                VerifyClosedAndIdle(horizontal);
            });

            var vertical = LoadSwipeControl(isHorizontal: false);

            RunOnUIThread.Execute(() =>
            {
                VerifySwipeContentOrientation(vertical, Orientation.Vertical);

                VerifyOrientationStaysFixedAfterItemsAreRemoved(
                    new ItemsSide("TopItems", () => vertical.TopItems, value => vertical.TopItems = value),
                    new ItemsSide("LeftItems", () => vertical.LeftItems, value => vertical.LeftItems = value));

                Verify.IsNull(vertical.LeftItems, "LeftItems after the rejected collection is removed");
                Verify.IsNull(vertical.RightItems, "RightItems are never assigned");
                Verify.IsNull(vertical.BottomItems, "BottomItems are never assigned");
                VerifySwipeContentOrientation(vertical, Orientation.Vertical);
                VerifyClosedAndIdle(vertical);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Assigning a non-empty collection whose items conflict with the orientation of a loaded SwipeControl is rejected with an ArgumentException by the property setter, for vertical items on a horizontal control and horizontal items on a vertical control.")]
        public void AssigningNonEmptyConflictingItemsToLoadedControlIsRejected()
        {
            var horizontal = LoadSwipeControl(isHorizontal: true);

            RunOnUIThread.Execute(() =>
            {
                VerifyConflictingNonEmptyItemsAssignmentIsRejected(
                    new ItemsSide("TopItems", () => horizontal.TopItems, value => horizontal.TopItems = value));

                VerifyItemTexts(horizontal.LeftItems, "Left");
                VerifySwipeContentOrientation(horizontal, Orientation.Horizontal);
                VerifyClosedAndIdle(horizontal);
            });

            var vertical = LoadSwipeControl(isHorizontal: false);

            RunOnUIThread.Execute(() =>
            {
                VerifyConflictingNonEmptyItemsAssignmentIsRejected(
                    new ItemsSide("LeftItems", () => vertical.LeftItems, value => vertical.LeftItems = value));

                VerifyItemTexts(vertical.TopItems, "Top");
                VerifySwipeContentOrientation(vertical, Orientation.Vertical);
                VerifyClosedAndIdle(vertical);
            });
        }

        [TestMethod]
        [TestProperty("Description", "SwipeControl log messages are raised through MUXControlsTestHooks.LoggingMessage according to the configured logging level: verbose and non-verbose at Verbose level, only non-verbose at Info level, none when disabled, and non-verbose with Info-only debug output.")]
        public void SwipeControlLoggingHonorsConfiguredLevels()
        {
            var messages = new List<LoggedMessage>();
            TypedEventHandler<object, MUXControlsTestHooksLoggingMessageEventArgs> handler = (sender, args) =>
            {
                if (sender is SwipeControl swipeControl)
                {
                    lock (messages)
                    {
                        messages.Add(new LoggedMessage { SenderName = swipeControl.Name, IsVerbose = args.IsVerboseLevel });
                    }
                }
            };

            RunOnUIThread.Execute(() => MUXControlsTestHooks.LoggingMessage += handler);
            try
            {
                // Verbose output and verbose logging: loading a control reports both verbose and non-verbose messages.
                SetSwipeControlLogging(loggingInfo: true, loggingVerbose: true);
                LoadSwipeControl(isHorizontal: true, name: "VerboseSwipeControl");
                VerifyLoggedMessageCounts(messages, "VerboseSwipeControl", expectVerbose: true, expectNonVerbose: true);

                // Verbose output but Info-level logging: only non-verbose messages are reported.
                SetSwipeControlLogging(loggingInfo: true, loggingVerbose: false);
                LoadSwipeControl(isHorizontal: true, name: "InfoSwipeControl");
                VerifyLoggedMessageCounts(messages, "InfoSwipeControl", expectVerbose: false, expectNonVerbose: true);

                // Verbose output still produces trace messages, but logging is disabled: none is reported.
                SetSwipeControlLogging(loggingInfo: false, loggingVerbose: false);
                LoadSwipeControl(isHorizontal: true, name: "SilentSwipeControl");
                VerifyLoggedMessageCounts(messages, "SilentSwipeControl", expectVerbose: false, expectNonVerbose: false);

                // Info-only debug output (verbose debug output off) and Info-level logging: Info output alone is enough for
                // non-verbose messages to be produced and reported.
                SetSwipeControlLogging(loggingInfo: true, loggingVerbose: false, verboseDebugOutput: false);
                LoadSwipeControl(isHorizontal: true, name: "InfoOutputSwipeControl");
                VerifyLoggedMessageCounts(messages, "InfoOutputSwipeControl", expectVerbose: false, expectNonVerbose: true);
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("SwipeControl", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("SwipeControl", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.LoggingMessage -= handler;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Without any user manipulation there is no last-interacted SwipeControl, so the SwipeTestHooks queries without a control report closed and not idle, unlike the per-control queries.")]
        public void SwipeTestHooksWithoutInteractedControlReportDefaults()
        {
            var swipeControl = LoadSwipeControl(isHorizontal: true);

            RunOnUIThread.Execute(() =>
            {
                // Precondition: the last-interacted control is only recorded while a user manipulation is in progress
                // (InteractingStateEntered), which requires touch/touchpad input. API tests inject no input, so no
                // SwipeControl on this UI thread can have been manipulated, whatever ran before this test.
                Verify.IsNull(SwipeTestHooks.GetLastInteractedWithSwipeControl(),
                    "Precondition: no SwipeControl has been manipulated on this UI thread (API tests inject no touch input).");
                Verify.IsFalse(SwipeTestHooks.GetIsOpen(null), "GetIsOpen(null) without a last-interacted control");
                Verify.IsFalse(SwipeTestHooks.GetIsIdle(null), "GetIsIdle(null) without a last-interacted control");

                // The per-control queries describe the loaded control itself.
                VerifyClosedAndIdle(swipeControl);
            });
        }

        // Loads a SwipeControl with one horizontal (LeftItems) or vertical (TopItems) item and waits for Loaded.
        private SwipeControl LoadSwipeControl(bool isHorizontal, string name = "")
        {
            SwipeControl swipeControl = null;
            using (var loaded = new ManualResetEvent(false))
            {
                RoutedEventHandler onLoaded = (sender, args) => loaded.Set();
                RunOnUIThread.Execute(() =>
                {
                    // String content is presented through a generated TextBlock, so re-applying a template never has to
                    // re-parent a UIElement that is still the child of the previous template's ContentPresenter.
                    swipeControl = new SwipeControl { Name = name };
                    if (isHorizontal)
                    {
                        swipeControl.Content = "Left content";
                        swipeControl.LeftItems = new SwipeItems { new SwipeItem { Text = "Left" } };
                    }
                    else
                    {
                        swipeControl.Content = "Top content";
                        swipeControl.TopItems = new SwipeItems { new SwipeItem { Text = "Top" } };
                    }
                    swipeControl.Loaded += onLoaded;
                    Content = swipeControl;
                    Content.UpdateLayout();
                });
                try
                {
                    Verify.IsTrue(loaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the SwipeControl to load");
                }
                finally
                {
                    RunOnUIThread.Execute(() => swipeControl.Loaded -= onLoaded);
                }
            }
            IdleSynchronizer.Wait();
            return swipeControl;
        }

        // Both sides conflict with the control's orientation, so the control rejects an item added to any collection it
        // tracks for either side. The rejection check reads the items of ALL sides: once one side holds a rejected item,
        // a change notification from any collection the control still tracks would be rejected too. That makes a stale
        // subscription to a replaced or nulled-out collection observable.
        private static void VerifyItemsTrackingFollowsAssignments(ItemsSide first, ItemsSide second)
        {
            var firstCurrent = AssignConflictingItemsReplacingAnother(first);
            first.Set(null);
            Verify.IsNull(first.Get(), first.Name + " set to null");

            // The second side now holds a rejected item, so a change tracked for any side would be rejected.
            var secondCurrent = AssignConflictingItemsReplacingAnother(second);
            VerifyDoesNotThrow(() => firstCurrent.Add(new SwipeItem { Text = first.Name + " after null" }),
                "A collection removed from " + first.Name + " by assigning null must no longer be tracked by the control.");
            Verify.AreEqual(2, firstCurrent.Count, "The collection removed from " + first.Name + " accepts the item.");

            second.Set(null);
            Verify.IsNull(second.Get(), second.Name + " set to null");

            // Put the conflict back on the first side, then check the collection removed from the second side.
            var conflicting = new SwipeItems();
            first.Set(conflicting);
            Verify.Throws<ArgumentException>(() => conflicting.Add(new SwipeItem { Text = first.Name + " conflicting" }),
                "The control must reject an item that conflicts with its orientation in " + first.Name + ".");
            Verify.AreEqual(1, conflicting.Count, "Precondition: the rejected item remains in " + first.Name + ".");
            VerifyDoesNotThrow(() => secondCurrent.Add(new SwipeItem { Text = second.Name + " after null" }),
                "A collection removed from " + second.Name + " by assigning null must no longer be tracked by the control.");
            Verify.AreEqual(2, secondCurrent.Count, "The collection removed from " + second.Name + " accepts the item.");

            first.Set(null);
        }

        // Assigns an empty collection to the side, replaces it with another empty collection, adds an item to the current
        // collection (rejected by the control because it conflicts with the orientation) and verifies that the replaced
        // collection is no longer tracked. Returns the current collection, which keeps the rejected item.
        private static SwipeItems AssignConflictingItemsReplacingAnother(ItemsSide side)
        {
            var replaced = new SwipeItems();
            side.Set(replaced);
            Verify.AreEqual(replaced, side.Get(), side.Name + " returns the assigned collection");

            var current = new SwipeItems();
            side.Set(current);
            Verify.AreEqual(current, side.Get(), side.Name + " returns the replacement collection");

            Verify.Throws<ArgumentException>(() => current.Add(new SwipeItem { Text = side.Name + " current" }),
                "The control must reject an item that conflicts with its orientation in the current " + side.Name + ".");

            // Precondition for the next check: SwipeItems appends before notifying, so the rejected item stays in the current
            // collection and the control's items now conflict with its orientation.
            Verify.AreEqual(1, current.Count, "Precondition: the rejected item remains in the current " + side.Name + ".");

            VerifyDoesNotThrow(() => replaced.Add(new SwipeItem { Text = side.Name + " replaced" }),
                "A collection replaced in " + side.Name + " must no longer be tracked by the control.");
            Verify.AreEqual(1, replaced.Count, "The replaced " + side.Name + " collection accepts the item.");

            return current;
        }

        // The loaded side holds the only items of a loaded control, so its template already fixed the orientation. Removes
        // those items, then verifies that the other orientation is still rejected (the control must not fall back to the
        // "no items yet" rule that only rejects horizontal and vertical items present at the same time) and that the
        // loaded orientation is still accepted.
        private static void VerifyOrientationStaysFixedAfterItemsAreRemoved(ItemsSide loaded, ItemsSide other)
        {
            VerifyDoesNotThrow(() => loaded.Set(null), "Removing the " + loaded.Name + " collection by assigning null must be accepted.");
            Verify.IsNull(loaded.Get(), loaded.Name + " set to null");
            Verify.IsNull(other.Get(), "Precondition: " + other.Name + " is not assigned.");

            // Only an EMPTY collection is assigned: the property setter itself is not under test here.
            var otherItems = new SwipeItems();
            VerifyDoesNotThrow(() => other.Set(otherItems), "Assigning an empty " + other.Name + " collection must be accepted.");
            Verify.AreEqual(otherItems, other.Get(), other.Name + " returns the assigned collection");

            Verify.Throws<ArgumentException>(() => otherItems.Add(new SwipeItem { Text = other.Name }),
                "The orientation fixed when the template was applied must still reject an item in " + other.Name +
                " after all " + loaded.Name + " were removed.");
            Verify.AreEqual(1, otherItems.Count, "Precondition: the rejected item remains in " + other.Name + ".");

            VerifyDoesNotThrow(() => other.Set(null), "Removing the rejected " + other.Name + " collection by assigning null must be accepted.");
            Verify.IsNull(other.Get(), other.Name + " set to null");

            // The control keeps its orientation: items of that orientation are accepted again.
            var restored = new SwipeItems();
            VerifyDoesNotThrow(() => loaded.Set(restored), "Assigning a new empty " + loaded.Name + " collection must be accepted.");
            VerifyDoesNotThrow(() => restored.Add(new SwipeItem { Text = loaded.Name + " restored" }),
                "An item in " + loaded.Name + " matches the control's orientation and must be accepted.");
            Verify.AreEqual(restored, loaded.Get(), loaded.Name + " returns the restored collection");
            VerifyItemTexts(loaded.Get(), loaded.Name + " restored");
        }

        // Assigns a NON-EMPTY collection that conflicts with the orientation of a loaded control. The rejection is thrown by
        // the property setter, so it is caught here, inside the UI-thread callback, and never escapes it.
        private static void VerifyConflictingNonEmptyItemsAssignmentIsRejected(ItemsSide side)
        {
            Verify.IsNull(side.Get(), "Precondition: " + side.Name + " is not assigned.");
            var rejected = new SwipeItems { new SwipeItem { Text = side.Name + " rejected" } };

            Exception thrown = null;
            try
            {
                side.Set(rejected);
            }
            catch (Exception e)
            {
                thrown = e;
            }
            Verify.IsNotNull(thrown, "Assigning a non-empty " + side.Name + " collection that conflicts with the control's orientation must be rejected.");
            Verify.IsTrue(thrown is ArgumentException, "The rejection of " + side.Name + " must be an ArgumentException, got " + thrown);
            Verify.AreEqual(1, rejected.Count, "The control does not change the rejected " + side.Name + " collection.");

            VerifyDoesNotThrow(() => side.Set(null), "Assigning null to " + side.Name + " after the rejection must be accepted.");
            Verify.IsNull(side.Get(), side.Name + " set to null");

            VerifyDoesNotThrow(() => rejected.Add(new SwipeItem { Text = side.Name + " after rejection" }),
                "The rejected " + side.Name + " collection must not be tracked by the control.");
            Verify.AreEqual(2, rejected.Count, "The rejected " + side.Name + " collection accepts the item.");
        }

        private static void VerifyGeneratedSwipeContentParts(SwipeControl swipeControl, Orientation expectedOrientation, string expectedContentText)
        {
            var rootGrid = VisualTreeHelper.GetChild(swipeControl, 0) as Grid;
            Verify.IsNotNull(rootGrid, "Template root grid");
            Verify.AreEqual("RootGrid", rootGrid.Name);
            Verify.AreEqual(2, rootGrid.Children.Count, "The generated SwipeContentRoot is added next to the template's ContentRoot.");

            var swipeContentRoot = rootGrid.Children[0] as Grid;
            Verify.IsNotNull(swipeContentRoot, "The generated SwipeContentRoot is the first (bottom-most) child.");
            Verify.AreEqual("SwipeContentRoot", swipeContentRoot.Name);
            Verify.AreEqual(1, swipeContentRoot.Children.Count, "SwipeContentRoot holds only the stack panel.");

            var stackPanel = swipeContentRoot.Children[0] as StackPanel;
            Verify.IsNotNull(stackPanel, "Generated SwipeContentStackPanel");
            Verify.AreEqual("SwipeContentStackPanel", stackPanel.Name);
            Verify.AreEqual(expectedOrientation, stackPanel.Orientation, "Stack panel orientation follows the control's items.");
            Verify.AreEqual(0, stackPanel.Children.Count, "No swipe item content is created while the control is closed.");

            var contentRoot = rootGrid.Children[1] as FrameworkElement;
            Verify.IsNotNull(contentRoot, "Template ContentRoot");
            Verify.AreEqual("ContentRoot", contentRoot.Name, "The template's ContentRoot stays above the generated parts.");
            var contentText = contentRoot.FindVisualChildByType<TextBlock>();
            Verify.IsNotNull(contentText, "Content is presented inside ContentRoot");
            Verify.AreEqual(expectedContentText, contentText.Text);
        }

        private static void VerifySwipeContentOrientation(SwipeControl swipeControl, Orientation expectedOrientation)
        {
            var stackPanel = swipeControl.FindVisualChildByName("SwipeContentStackPanel") as StackPanel;
            Verify.IsNotNull(stackPanel, "SwipeContentStackPanel");
            Verify.AreEqual(expectedOrientation, stackPanel.Orientation);
        }

        private static void VerifyClosedAndIdle(SwipeControl swipeControl)
        {
            Verify.IsFalse(SwipeTestHooks.GetIsOpen(swipeControl), "SwipeControl is closed");
            Verify.IsTrue(SwipeTestHooks.GetIsIdle(swipeControl), "SwipeControl is idle");
        }

        private static void VerifyItemTexts(IList<SwipeItem> items, params string[] expectedTexts)
        {
            // Index-based access only: SwipeItems does not support enumeration.
            Verify.AreEqual(expectedTexts.Length, items.Count, "Item count");
            for (int i = 0; i < expectedTexts.Length; i++)
            {
                Verify.AreEqual(expectedTexts[i], items[i].Text, "Text of item " + i);
            }
        }

        private static void VerifyDoesNotThrow(Action action, string message)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                Verify.Fail(message + " Unexpected exception: " + e);
            }
        }

        // Turns the trace producer on and changes the LoggingMessage level filter. By default the debug output is verbose, so
        // SwipeControlTrace::TraceInfo/TraceVerbose always run; with verboseDebugOutput: false the debug output is Info only
        // (s_IsDebugOutputEnabled on, s_IsVerboseDebugOutputEnabled off), so only TraceInfo runs.
        private static void SetSwipeControlLogging(bool loggingInfo, bool loggingVerbose, bool verboseDebugOutput = true)
        {
            RunOnUIThread.Execute(() =>
            {
                MUXControlsTestHooks.SetOutputDebugStringLevelForType("SwipeControl", isLoggingInfoLevel: true, isLoggingVerboseLevel: verboseDebugOutput);
                MUXControlsTestHooks.SetLoggingLevelForType("SwipeControl", isLoggingInfoLevel: loggingInfo, isLoggingVerboseLevel: loggingVerbose);
            });
        }

        private static void VerifyLoggedMessageCounts(List<LoggedMessage> messages, string senderName, bool expectVerbose, bool expectNonVerbose)
        {
            int verboseCount;
            int nonVerboseCount;
            lock (messages)
            {
                verboseCount = messages.FindAll(m => m.SenderName == senderName && m.IsVerbose).Count;
                nonVerboseCount = messages.FindAll(m => m.SenderName == senderName && !m.IsVerbose).Count;
            }
            Log.Comment(senderName + ": " + verboseCount + " verbose and " + nonVerboseCount + " non-verbose logging messages.");

            if (expectVerbose)
            {
                Verify.IsGreaterThanOrEqual(verboseCount, 1, senderName + " reports at least one verbose message.");
            }
            else
            {
                Verify.AreEqual(0, verboseCount, senderName + " must not report verbose messages.");
            }

            if (expectNonVerbose)
            {
                Verify.IsGreaterThanOrEqual(nonVerboseCount, 1, senderName + " reports at least one non-verbose message.");
            }
            else
            {
                Verify.AreEqual(0, nonVerboseCount, senderName + " must not report non-verbose messages.");
            }
        }

        private class LoggedMessage
        {
            public string SenderName { get; set; }
            public bool IsVerbose { get; set; }
        }

        private sealed class ItemsSide
        {
            public ItemsSide(string name, Func<SwipeItems> get, Action<SwipeItems> set)
            {
                Name = name;
                Get = get;
                Set = set;
            }

            public string Name { get; }
            public Func<SwipeItems> Get { get; }
            public Action<SwipeItems> Set { get; }
        }

        // Records the collection Count observed by each VectorChanged notification of a SwipeItems collection.
        private sealed class VectorChangedRecorder : IDisposable
        {
            private readonly IObservableVector<SwipeItem> _observable;
            private readonly List<int> _countsSeenByHandler = new List<int>();
            private bool _attached;

            public VectorChangedRecorder(SwipeItems items)
            {
                _observable = (object)items as IObservableVector<SwipeItem>;
                Verify.IsNotNull(_observable, "SwipeItems implements IObservableVector<SwipeItem>.");
                _observable.VectorChanged += OnVectorChanged;
                _attached = true;
            }

            public void VerifyCountsSeenByHandler(params int[] expectedCounts)
            {
                Verify.AreEqual(expectedCounts.Length, _countsSeenByHandler.Count, "Number of VectorChanged notifications");
                for (int i = 0; i < expectedCounts.Length; i++)
                {
                    Verify.AreEqual(expectedCounts[i], _countsSeenByHandler[i], "Count seen by VectorChanged notification " + i);
                }
            }

            public void Detach()
            {
                if (_attached)
                {
                    _observable.VectorChanged -= OnVectorChanged;
                    _attached = false;
                }
            }

            public void Dispose()
            {
                Detach();
            }

            private void OnVectorChanged(IObservableVector<SwipeItem> sender, IVectorChangedEventArgs args)
            {
                // The event arguments are not inspected (SwipeItems raises VectorChanged without arguments).
                _countsSeenByHandler.Add(sender is IList<SwipeItem> list ? list.Count : -1);
            }
        }
    }
}
