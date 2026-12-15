// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading;
using Windows.Foundation;
using Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using LayoutsTestHooks = Microsoft.UI.Private.Controls.LayoutsTestHooks;
using MUXControlsTestHooks = Microsoft.UI.Private.Controls.MUXControlsTestHooks;
using RepeaterTestHooks = Microsoft.UI.Private.Controls.RepeaterTestHooks;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.RepeaterApiTestGuard;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
#if CSWINRT3_0
    using ObjectLayoutsTestHooksLinedFlowLayoutInvalidatedHandler = global::System.EventHandler<object, global::Microsoft.UI.Private.Controls.LayoutsTestHooksLinedFlowLayoutInvalidatedEventArgs>;
    using ObjectLayoutsTestHooksLinedFlowLayoutItemLockedHandler = global::System.EventHandler<object, global::Microsoft.UI.Private.Controls.LayoutsTestHooksLinedFlowLayoutItemLockedEventArgs>;
    using ObjectMUXControlsTestHooksLoggingMessageHandler = global::System.EventHandler<object, global::Microsoft.UI.Private.Controls.MUXControlsTestHooksLoggingMessageEventArgs>;
    using LinedFlowLayoutItemsInfoRequestedHandler = global::System.EventHandler<LinedFlowLayout, LinedFlowLayoutItemsInfoRequestedEventArgs>;
    using LinedFlowLayoutObjectHandler = global::System.EventHandler<LinedFlowLayout, object>;
    using LayoutObjectHandler = global::System.EventHandler<Layout, object>;
#else
    using ObjectLayoutsTestHooksLinedFlowLayoutInvalidatedHandler = global::Windows.Foundation.TypedEventHandler<object, global::Microsoft.UI.Private.Controls.LayoutsTestHooksLinedFlowLayoutInvalidatedEventArgs>;
    using ObjectLayoutsTestHooksLinedFlowLayoutItemLockedHandler = global::Windows.Foundation.TypedEventHandler<object, global::Microsoft.UI.Private.Controls.LayoutsTestHooksLinedFlowLayoutItemLockedEventArgs>;
    using ObjectMUXControlsTestHooksLoggingMessageHandler = global::Windows.Foundation.TypedEventHandler<object, global::Microsoft.UI.Private.Controls.MUXControlsTestHooksLoggingMessageEventArgs>;
    using LinedFlowLayoutItemsInfoRequestedHandler = global::Windows.Foundation.TypedEventHandler<LinedFlowLayout, LinedFlowLayoutItemsInfoRequestedEventArgs>;
    using LinedFlowLayoutObjectHandler = global::Windows.Foundation.TypedEventHandler<LinedFlowLayout, object>;
    using LayoutObjectHandler = global::Windows.Foundation.TypedEventHandler<Layout, object>;
#endif

    [TestClass]
    public partial class LinedFlowLayoutTests : ApiTestBase
    {
        private const double c_lineHeight = 50.0;

        [TestMethod]
        [TestProperty("Description", "Verifies the LinedFlowLayout default property values.")]
        public void VerifyDefaultPropertyValues()
        {
            RunOnUIThread.Execute(() =>
            {
                LinedFlowLayout linedFlowLayout = new LinedFlowLayout();
                Verify.IsNotNull(linedFlowLayout);

                Log.Comment("Verifying LinedFlowLayout default property values");
                Verify.AreEqual(0.0, linedFlowLayout.ActualLineHeight);
                Verify.AreEqual(double.NaN, linedFlowLayout.LineHeight);
                Verify.AreEqual(0.0, linedFlowLayout.LineSpacing);
                Verify.AreEqual(0.0, linedFlowLayout.MinItemSpacing);
                Verify.AreEqual(LinedFlowLayoutItemsJustification.Start, linedFlowLayout.ItemsJustification);
                Verify.AreEqual(LinedFlowLayoutItemsStretch.None, linedFlowLayout.ItemsStretch);
            });
        }

        // Scenario: call LockItemToLine with negative, too-large and int.MaxValue indexes, on a detached layout and a
        //           laid-out one.
        // Expected: every out-of-range call fails with E_BOUNDS.
        // A failure means: invalid indexes could corrupt the layout's line bookkeeping instead of being rejected.
        [TestMethod]
        [TestProperty("Description", "Verifies LockItemToLine rejects out-of-range item indexes, including when the layout has no items.")]
        public void VerifyLockItemToLineThrowsForOutOfRangeIndex()
        {
            try
            {
                ItemsRepeater repeater = null;
                LinedFlowLayout linedFlowLayout = null;

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("LinedFlowLayout not attached to any ItemsRepeater has no items.");
                    VerifyThrowsWithHResult(E_BOUNDS, () => new LinedFlowLayout().LockItemToLine(0), "LockItemToLine(0) on detached layout");

                    repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, 20), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    VerifyThrowsWithHResult(E_BOUNDS, () => linedFlowLayout.LockItemToLine(-1), "LockItemToLine(-1)");
                    VerifyThrowsWithHResult(E_BOUNDS, () => linedFlowLayout.LockItemToLine(20), "LockItemToLine(itemCount)");
                    VerifyThrowsWithHResult(E_BOUNDS, () => linedFlowLayout.LockItemToLine(int.MaxValue), "LockItemToLine(int.MaxValue)");
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: call LockItemToLine on a LinedFlowLayout whose repeater was never measured.
        // Expected: valid indexes return -1 (line unknown yet) and the item count index fails with E_BOUNDS.
        // A failure means: apps could lock items to a made-up line before the layout knows how many items fit per line.
        [TestMethod]
        [TestProperty("Description", "Verifies LockItemToLine returns -1 when no measure pass has established an average items-per-line yet.")]
        public void VerifyLockItemToLineReturnsMinusOneBeforeFirstMeasure()
        {
            RunOnUIThread.Execute(() =>
            {
                var linedFlowLayout = new LinedFlowLayout() { LineHeight = c_lineHeight };
                var repeater = new ItemsRepeater() {
                    Layout = linedFlowLayout,
                    ItemsSource = CreateItems(Enumerable.Repeat(100.0, 10))
                };

                // The repeater is not in the live tree, so no measure pass happened.
                Verify.AreEqual(-1, linedFlowLayout.LockItemToLine(0));
                Verify.AreEqual(-1, linedFlowLayout.LockItemToLine(5));
                Verify.AreEqual(-1, linedFlowLayout.LockItemToLine(9));
                VerifyThrowsWithHResult(E_BOUNDS, () => linedFlowLayout.LockItemToLine(10), "LockItemToLine(itemCount) before measure");
            });
        }

        // Scenario: lay out 100px items in a 520px wide LinedFlowLayout; call LockItemToLine for first, middle and last
        //           items.
        // Expected: each call returns the line the item is arranged on, and repeated calls return the same line.
        // A failure means: locked items could be kept on a different line than the one they are displayed on.
        [TestMethod]
        [TestProperty("Description", "Verifies LockItemToLine returns the line on which each realized item is actually arranged, for first, middle and last items, and is idempotent.")]
        public void VerifyLockItemToLineReturnsArrangedLineIndex()
        {
            VerifyLockItemToLineReturnsArrangedLineIndex(useItemsInfoRequested: false);
        }

        // Scenario: same as the previous test, while the ItemsInfoRequested handler supplies the aspect ratio of every
        //           item.
        // Expected: LockItemToLine returns the arranged line for first, middle and last items and is idempotent.
        // A failure means: apps that provide items info could get wrong line indexes from LockItemToLine.
        [TestMethod]
        [TestProperty("Description", "Same as VerifyLockItemToLineReturnsArrangedLineIndex while the ItemsInfoRequested handler supplies all aspect ratios (fast path).")]
        public void VerifyLockItemToLineReturnsArrangedLineIndexWithItemsInfo()
        {
            VerifyLockItemToLineReturnsArrangedLineIndex(useItemsInfoRequested: true);
        }

        private void VerifyLockItemToLineReturnsArrangedLineIndex(bool useItemsInfoRequested)
        {
            try
            {
                const int itemCount = 23;
                const double lineSpacing = 10.0;
                ItemsRepeater repeater = null;
                LinedFlowLayout linedFlowLayout = null;
                int itemsInfoRequestedCount = 0;

                RunOnUIThread.Execute(() =>
                {
                    repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, itemCount), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                    linedFlowLayout.LineSpacing = lineSpacing;

                    if (useItemsInfoRequested)
                    {
                        linedFlowLayout.ItemsInfoRequested += (sender, args) =>
                        {
                            itemsInfoRequestedCount++;
                            args.ItemsRangeStartIndex = 0;
                            args.SetDesiredAspectRatios(Enumerable.Repeat(100.0 / c_lineHeight, itemCount).ToArray());
                        };
                    }
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    if (useItemsInfoRequested)
                    {
                        Verify.IsGreaterThan(itemsInfoRequestedCount, 0, "ItemsInfoRequested must have been raised.");
                    }

                    var lineOfItem = new int[itemCount];
                    for (int i = 0; i < itemCount; i++)
                    {
                        var element = repeater.TryGetElement(i);
                        Verify.IsNotNull(element, $"Item {i} is expected to be realized.");
                        var offset = GetOffset(element, repeater);
                        double line = offset.Y / (c_lineHeight + lineSpacing);
                        lineOfItem[i] = (int)Math.Round(line);
                        Verify.IsLessThan(Math.Abs(line - lineOfItem[i]), 0.05, $"Item {i} Y={offset.Y} must be aligned to a line.");
                    }

                    int lastLine = lineOfItem[itemCount - 1];
                    Log.Comment($"Item lines: {string.Join(",", lineOfItem)}");
                    Verify.IsGreaterThan(lastLine, 1, "The scenario requires at least three lines.");

                    int firstLocked = linedFlowLayout.LockItemToLine(0);
                    Verify.AreEqual(0, firstLocked, "The first item is on line 0.");

                    foreach (int itemIndex in new int[] { 1, itemCount / 2, itemCount - 2 })
                    {
                        int locked = linedFlowLayout.LockItemToLine(itemIndex);
                        Verify.AreEqual(lineOfItem[itemIndex], locked, $"LockItemToLine({itemIndex})");
                        Verify.AreEqual(locked, linedFlowLayout.LockItemToLine(itemIndex), $"LockItemToLine({itemIndex}) is idempotent");
                    }

                    Verify.AreEqual(lastLine, linedFlowLayout.LockItemToLine(itemCount - 1), "The last item is on the last line.");
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: lock items to lines, then change the collection; also change it while nothing is locked.
        // Expected: ItemsUnlocked is raised synchronously once per change that invalidates locks, and not raised when
        //           nothing is locked.
        // A failure means: apps would not learn that their locked items were released and could show stale positions.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsUnlocked is raised synchronously when the collection changes or the layout is detached while items are locked, and not raised when nothing is locked.")]
        public void VerifyItemsUnlockedRaisedWhenLocksAreInvalidated()
        {
            try
            {
                ItemsRepeater repeater = null;
                LinedFlowLayout linedFlowLayout = null;
                ObservableCollection<UIElement> items = null;
                int itemsUnlockedCount = 0;

                RunOnUIThread.Execute(() =>
                {
                    repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, 15), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                    items = (ObservableCollection<UIElement>)repeater.ItemsSource;
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    linedFlowLayout.ItemsUnlocked += (sender, args) =>
                    {
                        Verify.AreSame(linedFlowLayout, sender);
                        Verify.IsNull(args);
                        itemsUnlockedCount++;
                    };

                    Log.Comment("Collection change without locked items does not raise ItemsUnlocked.");
                    items.Add(CreateItem(100.0));
                    Verify.AreEqual(0, itemsUnlockedCount);
                    Content.UpdateLayout();
                    Verify.AreEqual(0, itemsUnlockedCount);

                    Log.Comment("Locking a middle item, then changing the collection, raises ItemsUnlocked once.");
                    Verify.IsGreaterThanOrEqual(linedFlowLayout.LockItemToLine(7), 0);
                    items.Add(CreateItem(100.0));
                    Verify.AreEqual(1, itemsUnlockedCount);

                    Log.Comment("The previous change cleared the locks, so a new change does not raise it again.");
                    items.RemoveAt(items.Count - 1);
                    Verify.AreEqual(1, itemsUnlockedCount);
                    Content.UpdateLayout();

                    Log.Comment("Locking only the first item also raises ItemsUnlocked on invalidation.");
                    Verify.AreEqual(0, linedFlowLayout.LockItemToLine(0));
                    items.RemoveAt(items.Count - 1);
                    Verify.AreEqual(2, itemsUnlockedCount);
                    Content.UpdateLayout();
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: lock an item to a line, then replace the repeater's LinedFlowLayout with a StackLayout.
        // Expected: ItemsUnlocked is raised synchronously exactly once.
        // A failure means: apps would not learn that their locked items were released when the layout was swapped.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsUnlocked is raised synchronously when a LinedFlowLayout with locked items is detached from its ItemsRepeater.")]
        public void VerifyItemsUnlockedRaisedWhenLayoutDetached()
        {
            try
            {
                ItemsRepeater repeater = null;
                LinedFlowLayout linedFlowLayout = null;
                int itemsUnlockedCount = 0;

                RunOnUIThread.Execute(() =>
                {
                    repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, 15), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    linedFlowLayout.ItemsUnlocked += (sender, args) => itemsUnlockedCount++;

                    Verify.IsGreaterThanOrEqual(linedFlowLayout.LockItemToLine(3), 0);
                    repeater.Layout = new StackLayout();
                    Verify.AreEqual(1, itemsUnlockedCount);
                    Content.UpdateLayout();
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: arrange three 100px items on a 500px line for every ItemsJustification value with
        //           ItemsStretch=None.
        // Expected: items keep their width and are placed at the X offsets defined by each justification (start,
        //           center, end, spacing).
        // A failure means: item alignment within a line would not match the ItemsJustification the app selected.
        [TestMethod]
        [TestProperty("Description", "Verifies item positions for every ItemsJustification value when ItemsStretch is None and the line is not full.")]
        public void VerifyItemsJustificationWithoutStretch()
        {
            try
            {
                // Three 100px items in a 500px wide layout leave 200px of extra width on the single line.
                var expectations = new Dictionary<LinedFlowLayoutItemsJustification, double[]>()
                {
                    { LinedFlowLayoutItemsJustification.Start, new double[] { 0, 100, 200 } },
                    { LinedFlowLayoutItemsJustification.Center, new double[] { 100, 200, 300 } },
                    { LinedFlowLayoutItemsJustification.End, new double[] { 200, 300, 400 } },
                    { LinedFlowLayoutItemsJustification.SpaceEvenly, new double[] { 50, 200, 350 } },
                    { LinedFlowLayoutItemsJustification.SpaceAround, new double[] { 200.0 / 6.0, 200, 400 - 200.0 / 6.0 } },
                    { LinedFlowLayoutItemsJustification.SpaceBetween, new double[] { 0, 200, 400 } },
                };

                foreach (var expectation in expectations)
                {
                    ItemsRepeater repeater = null;
                    LinedFlowLayout linedFlowLayout = null;

                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"ItemsJustification={expectation.Key}");
                        repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, 3), repeaterWidth: 500.0, linedFlowLayout: out linedFlowLayout);
                        linedFlowLayout.ItemsJustification = expectation.Key;
                        Verify.AreEqual(LinedFlowLayoutItemsStretch.None, linedFlowLayout.ItemsStretch);
                    });

                    SettleLayout();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(c_lineHeight, linedFlowLayout.ActualLineHeight);
                        for (int i = 0; i < 3; i++)
                        {
                            var element = (FrameworkElement)repeater.TryGetElement(i);
                            var offset = GetOffset(element, repeater);
                            Log.Comment($"Item {i}: X={offset.X}, Y={offset.Y}, ActualWidth={element.ActualWidth}");
                            Verify.IsLessThan(Math.Abs(offset.X - expectation.Value[i]), 1.0, $"Item {i} X");
                            Verify.AreEqual(0.0, offset.Y, $"Item {i} Y");
                            Verify.IsLessThan(Math.Abs(element.ActualWidth - 100.0), 1.0, $"Item {i} width is not stretched");
                        }

                        DetachLayoutsCore();
                        Content = null;
                    });

                    IdleSynchronizer.Wait();
                }
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: host the layout in a horizontal StackPanel (infinite width) for several justification and stretch
        //           combinations.
        // Expected: all items are placed on one line separated by MinItemSpacing, with the leading offset of
        //           SpaceEvenly/SpaceAround.
        // A failure means: LinedFlowLayout inside an unconstrained container would size or position items incorrectly.
        [TestMethod]
        [TestProperty("Description", "Verifies that with an infinite available width all items are measured and arranged on a single line using MinItemSpacing and the SpaceEvenly/SpaceAround leading offset.")]
        public void VerifyUnconstrainedWidthArrangesSingleLine()
        {
            try
            {
                const double minItemSpacing = 10.0;
                var widths = new double[] { 40, 60, 80, 100 };
                // Leading offset per justification: SpaceEvenly -> MinItemSpacing, SpaceAround -> MinItemSpacing / 2, others -> 0.
                var leadingOffsets = new Dictionary<LinedFlowLayoutItemsJustification, double>()
                {
                    { LinedFlowLayoutItemsJustification.Start, 0 },
                    { LinedFlowLayoutItemsJustification.End, 0 },
                    { LinedFlowLayoutItemsJustification.SpaceEvenly, minItemSpacing },
                    { LinedFlowLayoutItemsJustification.SpaceAround, minItemSpacing / 2 },
                };

                foreach (var stretch in new LinedFlowLayoutItemsStretch[] { LinedFlowLayoutItemsStretch.None, LinedFlowLayoutItemsStretch.Fill })
                {
                    foreach (var leadingOffset in leadingOffsets)
                    {
                        ItemsRepeater repeater = null;
                        LinedFlowLayout linedFlowLayout = null;

                        RunOnUIThread.Execute(() =>
                        {
                            Log.Comment($"ItemsStretch={stretch}, ItemsJustification={leadingOffset.Key}");
                            linedFlowLayout = KeepAlive(new LinedFlowLayout() {
                                LineHeight = c_lineHeight,
                                MinItemSpacing = minItemSpacing,
                                ItemsJustification = leadingOffset.Key,
                                ItemsStretch = stretch
                            });
                            repeater = new ItemsRepeater() {
                                Layout = linedFlowLayout,
                                ItemsSource = CreateItems(widths),
                                VerticalAlignment = VerticalAlignment.Top
                            };

                            // A horizontal StackPanel measures its children with an infinite width.
                            _repeaters.Add(repeater);
                            var panel = new StackPanel() { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Top };
                            panel.Children.Add(repeater);
                            Content = panel;
                        });

                        SettleLayout();

                        RunOnUIThread.Execute(() =>
                        {
                            double expectedDesiredWidth = widths.Sum() + (widths.Length - 1) * minItemSpacing;
                            Log.Comment($"Repeater DesiredSize={repeater.DesiredSize}");
                            Verify.IsLessThan(Math.Abs(repeater.DesiredSize.Width - expectedDesiredWidth), 0.5, "Desired width is the sum of the item widths plus spacing.");
                            Verify.IsLessThan(Math.Abs(repeater.DesiredSize.Height - c_lineHeight), 0.5, "A single line is laid out.");

                            double expectedX = stretch == LinedFlowLayoutItemsStretch.None ? leadingOffset.Value : 0.0;
                            for (int i = 0; i < widths.Length; i++)
                            {
                                var element = (FrameworkElement)repeater.TryGetElement(i);
                                Verify.IsNotNull(element, $"Item {i} is realized.");
                                var offset = GetOffset(element, repeater);
                                Log.Comment($"Item {i}: X={offset.X}, Y={offset.Y}");
                                Verify.IsLessThan(Math.Abs(offset.X - expectedX), 0.5, $"Item {i} X");
                                Verify.AreEqual(0.0, offset.Y, $"Item {i} Y");
                                expectedX += widths[i] + minItemSpacing;
                            }

                            DetachLayoutsCore();
                            Content = null;
                        });

                        IdleSynchronizer.Wait();
                    }
                }
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: assign one LinedFlowLayout instance to two live ItemsRepeaters, then detach it and reuse it.
        // Expected: the second assignment fails while the first repeater uses it, and reuse works once it is detached.
        // A failure means: two repeaters could silently share one layout and corrupt each other's layout state.
        [TestMethod]
        [TestProperty("Description", "Verifies a LinedFlowLayout instance cannot be used by two ItemsRepeaters at once but can be reused once detached.")]
        public void VerifyLinedFlowLayoutCannotBeShared()
        {
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    var repeater1 = new ItemsRepeater() { Layout = linedFlowLayout, ItemsSource = CreateItems(Enumerable.Repeat(50.0, 3)) };
                    var repeater2 = new ItemsRepeater() { ItemsSource = CreateItems(Enumerable.Repeat(50.0, 3)) };

                    VerifyThrowsWithHResult(E_INVALID_OPERATION, () => repeater2.Layout = linedFlowLayout, "Sharing the layout with a second ItemsRepeater");

                    Log.Comment("Once the first ItemsRepeater releases the layout, another ItemsRepeater can use it.");
                    repeater1.Layout = null;
                    var repeater3 = new ItemsRepeater() {
                        ItemsSource = CreateItems(Enumerable.Repeat(50.0, 4)),
                        Layout = linedFlowLayout,
                        Width = 300,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(repeater3);
                    Content = repeater3;
                    Content.UpdateLayout();

                    Verify.AreEqual(c_lineHeight, linedFlowLayout.ActualLineHeight);
                    for (int i = 0; i < 4; i++)
                    {
                        Verify.IsNotNull(repeater3.TryGetElement(i), $"Item {i} is realized by the new owner.");
                    }
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: read RequestedRangeStartIndex/Length without items info, then with ItemsInfoRequested covering all
        //           items.
        // Expected: the range is -1/0 without items info and 0/ItemCount when info for the whole collection is
        //           provided.
        // A failure means: apps would supply items info for the wrong range of items.
        [TestMethod]
        [TestProperty("Description", "Verifies RequestedRangeStartIndex/RequestedRangeLength without items info (-1/0) and when ItemsInfoRequested provides info for the whole collection (0/ItemCount).")]
        public void VerifyRequestedRangeReflectsItemsInfo()
        {
            try
            {
                const int itemCount = 12;
                ItemsRepeater repeater = null;
                LinedFlowLayout linedFlowLayout = null;
                int itemsInfoRequestedCount = 0;

                RunOnUIThread.Execute(() =>
                {
                    var detachedLayout = new LinedFlowLayout();
                    Verify.AreEqual(-1, detachedLayout.RequestedRangeStartIndex);
                    Verify.AreEqual(0, detachedLayout.RequestedRangeLength);

                    repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, itemCount), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Regular path without ItemsInfoRequested handler: no items info.");
                    Verify.AreEqual(-1, linedFlowLayout.RequestedRangeStartIndex);
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeLength);

                    linedFlowLayout.ItemsInfoRequested += (sender, args) =>
                    {
                        itemsInfoRequestedCount++;
                        args.ItemsRangeStartIndex = 0;
                        args.SetDesiredAspectRatios(Enumerable.Repeat(2.0, itemCount).ToArray());
                    };
                    linedFlowLayout.InvalidateItemsInfo();
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThan(itemsInfoRequestedCount, 0);
                    Log.Comment("Items info provided for the entire collection: the whole collection is the requested range.");
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex);
                    Verify.AreEqual(itemCount, linedFlowLayout.RequestedRangeLength);
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: lay out a repeater with a LinedFlowLayout, drop all references and force garbage collection while
        //           its timer may run.
        // Expected: the layout is released without crashing and a new repeater still lays out normally afterwards.
        // Ignored: reproduces a process crash when a LinedFlowLayout is released off the UI thread (PC-LFL-TIMER);
        //          currently it can crash the test host depending on when the finalizer runs.
        [TestMethod]
        [TestProperty("Ignore", "True")] // Product concern PC-LFL-TIMER (bug pending): releasing a LinedFlowLayout off the UI thread crashes the process (~LinedFlowLayout -> InvalidateMeasureTimerStop -> DispatcherTimer.IsEnabled throws -> terminate, 0xC0000409); a use-after-free in InvalidateMeasureTimerTick was also observed.
        [TestProperty("Description", "Verifies that releasing an ItemsRepeater and its LinedFlowLayout while the layout's asynchronous measure timer may still be running does not crash when the timer would have ticked.")]
        public void VerifyReleasingLinedFlowLayoutWithRunningMeasureTimerDoesNotCrash()
        {
            var weakLayout = CreateAndReleaseLinedFlowLayout();

            for (int attempt = 0; attempt < 3 && weakLayout.IsAlive; attempt++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                IdleSynchronizer.Wait();
            }

            // Give the layout's measure timer time to reach its next ticks (its interval grows with each tick).
            for (int wait = 0; wait < 10; wait++)
            {
                global::System.Threading.Thread.Sleep(500);
                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                var probe = new ItemsRepeater() { ItemsSource = Enumerable.Range(0, 3).ToList() };
                Content = probe;
                Content.UpdateLayout();
                Verify.IsNotNull(probe.TryGetElement(0), "The test host is still responsive.");
            });
        }

        private WeakReference CreateAndReleaseLinedFlowLayout()
        {
            WeakReference weakLayout = null;
            RunOnUIThread.Execute(() =>
            {
                var linedFlowLayout = new LinedFlowLayout() { LineHeight = c_lineHeight };
                var repeater = new ItemsRepeater() {
                    Layout = linedFlowLayout,
                    ItemsSource = CreateItems(Enumerable.Range(0, 30).Select(i => 40.0 + (i % 5) * 20.0)),
                    Width = 520.0
                };
                weakLayout = new WeakReference(linedFlowLayout);
                Content = repeater;
                Content.UpdateLayout();
                Content = null;
            });
            return weakLayout;
        }

        // Scenario: in a scrolling, virtualizing LinedFlowLayout of 300 variable-width items whose aspect ratios are supplied
        //           through ItemsInfoRequested, lock two items to their lines, scroll far down and back to the top, then change
        //           the aspect ratios (narrower items before item 10, total width unchanged) and call InvalidateItemsInfo.
        // Expected: no ItemsUnlocked is raised, LockItemToLine keeps returning the same line for both items, and both are
        //           displayed on that line - including item 10 after the ratio change, although an unlocked layout with the new
        //           ratios puts item 10 on a different line.
        // A failure means: locked items (for example an item the user is interacting with) could jump to another line.
        [TestMethod]
        [TestProperty("Description", "Verifies items locked with LockItemToLine keep their line across scrolling and aspect ratio changes in a virtualizing LinedFlowLayout fed by ItemsInfoRequested.")]
        public void VerifyLockedItemsKeepTheirLinesWhileScrolling()
        {
            const int itemCount = 300;
            Func<int, double> widthOf = (i) => 40.0 + (i % 5) * 20.0;
            // Items 0-9 become narrow and items 290-299 absorb the difference, so the total width (and with it the average
            // number of items per line, which would unlock items) stays the same while the first lines are re-composed.
            Func<int, double> perturbedWidthOf = (i) => i < 10 ? 20.0 : (i >= itemCount - 10 ? widthOf(i) + 60.0 : widthOf(i));
            bool usePerturbedWidths = false;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            int itemsUnlockedCount = 0;
            int lockedLine3 = -1, lockedLine10 = -1, unlockedPerturbedLine10 = -1;
            LinedFlowLayout referenceLayout = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);

            try
            {
                // Reference: where an unlocked layout places item 10 with the perturbed aspect ratios.
                RunOnUIThread.Execute(() =>
                {
                    referenceLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    referenceLayout.ItemsInfoRequested += (sender, args) => SetAspectRatios(args, perturbedWidthOf);
                    var referenceRepeater = new ItemsRepeater() {
                        Layout = referenceLayout,
                        ItemsSource = CreateItems(Enumerable.Range(0, itemCount).Select(perturbedWidthOf)),
                        Width = 520.0
                    };
                    _repeaters.Add(referenceRepeater);
                    Content = new ScrollViewer() { Content = referenceRepeater, Height = 300, Width = 540 };
                });
                SettleLayout();
                RunOnUIThread.Execute(() =>
                {
                    unlockedPerturbedLine10 = referenceLayout.LockItemToLine(10);
                    Log.Comment($"Unlocked layout with the perturbed ratios: item 10 -> line {unlockedPerturbedLine10}");
                    // Detach the reference layout (stops its measure timer); the scenario below replaces Content.
                    DetachLayoutsCore();
                });

                RunOnUIThread.Execute(() =>
                {
                    linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    linedFlowLayout.ItemsInfoRequested += (sender, args) => SetAspectRatios(args, usePerturbedWidths ? perturbedWidthOf : widthOf);
                    linedFlowLayout.ItemsUnlocked += (sender, args) => itemsUnlockedCount++;
                    repeater = new ItemsRepeater() {
                        Layout = linedFlowLayout,
                        ItemsSource = CreateItems(Enumerable.Range(0, itemCount).Select(widthOf)),
                        Width = 520.0
                    };
                    _repeaters.Add(repeater);
                    scrollViewer = new ScrollViewer() { Content = repeater, Height = 300, Width = 540 };
                    scrollViewer.ViewChanged += (sender, args) =>
                    {
                        if (!args.IsIntermediate)
                        {
                            viewChanged.Set();
                        }
                    };
                    Content = scrollViewer;
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    lockedLine3 = linedFlowLayout.LockItemToLine(3);
                    lockedLine10 = linedFlowLayout.LockItemToLine(10);
                    Log.Comment($"Locked lines: item 3 -> {lockedLine3}, item 10 -> {lockedLine10}");
                    Verify.IsGreaterThanOrEqual(lockedLine3, 0);
                    Verify.IsGreaterThanOrEqual(lockedLine10, lockedLine3);
                    Verify.IsTrue(scrollViewer.ChangeView(null, 3000, null, disableAnimation: true));
                });
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling down.");
                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(repeater.TryGetElement(3), "Item 3 is recycled while scrolled away.");
                    Verify.IsTrue(scrollViewer.ChangeView(null, 0, null, disableAnimation: true));
                });
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling back.");
                // The first measure pass after the jump can still get the scroll anchor from before it. LinedFlowLayout then keeps the
                // lines around that anchor realized for a few more measure passes, which it schedules itself.
                SettleLayoutUntil(() => repeater.TryGetElement(3) != null);

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, itemsUnlockedCount, "Scrolling does not unlock items.");
                    Verify.AreEqual(lockedLine3, linedFlowLayout.LockItemToLine(3));
                    Verify.AreEqual(lockedLine10, linedFlowLayout.LockItemToLine(10));
                    foreach (var entry in new[] { Tuple.Create(3, lockedLine3), Tuple.Create(10, lockedLine10) })
                    {
                        var element = repeater.TryGetElement(entry.Item1);
                        Verify.IsNotNull(element, $"Item {entry.Item1} is realized again.");
                        var offset = GetOffset(element, repeater);
                        Log.Comment($"Item {entry.Item1}: Y={offset.Y}");
                        Verify.IsLessThan(Math.Abs(offset.Y - entry.Item2 * c_lineHeight), 1.0, $"Item {entry.Item1} is displayed on its locked line.");
                    }

                    // Re-compose the first lines: without its lock, item 10 would move to unlockedPerturbedLine10.
                    Verify.AreNotEqual(lockedLine10, unlockedPerturbedLine10, "Precondition: the new aspect ratios move an unlocked item 10 to another line.");
                    usePerturbedWidths = true;
                    linedFlowLayout.InvalidateItemsInfo();
                });
                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, itemsUnlockedCount, "Changing the aspect ratios without changing the average items per line does not unlock items.");
                    Verify.AreEqual(lockedLine10, linedFlowLayout.LockItemToLine(10), "Item 10 keeps its locked line after the aspect ratio change.");
                    var element10 = repeater.TryGetElement(10);
                    Verify.IsNotNull(element10);
                    var offset10 = GetOffset(element10, repeater);
                    Log.Comment($"Item 10 after the aspect ratio change: Y={offset10.Y}");
                    Verify.IsLessThan(Math.Abs(offset10.Y - lockedLine10 * c_lineHeight), 1.0, "Item 10 is still displayed on its locked line.");
                });
            }
            finally
            {
                // Always stop the layouts' measure timers, even when an assertion fails (PC-LFL-TIMER).
                DetachLayouts();
            }
        }

        // Scenario: host an ItemsRepeater with LinedFlowLayout inside a zero-height ScrollPresenter (scrollViewport == 0.0,
        //           leaving m_firstFrozenItemIndex and m_lastFrozenItemIndex at -1), mutate both a middle item's width and
        //           the first item's width across separate layout passes, re-measure with unchanged widths, and then expand
        //           the viewport to a non-zero height.
        // Expected: every zero-viewport measure pass succeeds without crashing, measures the full still-sized realized item
        //           range, and lays out the updated item widths once the viewport becomes non-zero.
        // A failure means: ComputeFrozenItemsAndLayout clamped (-1, -1) to the first realized item or passed -1 into
        //           MeasureItemRangeRegularPath when the frozen range was empty.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayout handles item desired-width changes while viewport height is 0 without crashing.")]
        public void VerifyDesiredWidthChangeWhileViewportZeroDoesNotCrash()
        {
            try
            {
                ObservableCollection<UIElement> items = null;
                ItemsRepeater repeater = null;
                ScrollPresenter scrollPresenter = null;

                RunOnUIThread.Execute(() =>
                {
                    var layout = KeepAlive(new LinedFlowLayout()
                    {
                        ItemsStretch = LinedFlowLayoutItemsStretch.Fill,
                        LineHeight = c_lineHeight,
                        LineSpacing = 5.0,
                        MinItemSpacing = 5.0
                    });

                    items = new ObservableCollection<UIElement>();
                    for (int i = 0; i < 13; i++)
                    {
                        items.Add(new Border()
                        {
                            Width = 90.0,
                            MinWidth = 70.0,
                            Height = c_lineHeight
                        });
                    }

                    repeater = new ItemsRepeater()
                    {
                        Layout = layout,
                        ItemsSource = items,
                        HorizontalAlignment = HorizontalAlignment.Stretch,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(repeater);

                    scrollPresenter = new ScrollPresenter()
                    {
                        Content = repeater,
                        ContentOrientation = ScrollingContentOrientation.Vertical,
                        Width = 500.0,
                        Height = 0.0
                    };

                    Content = scrollPresenter;
                    Content.UpdateLayout();

                    // 1. Mutate a middle item while scrollViewport == 0.0 so EnsureAndMeasureItemRange must cover
                    //    the full still-sized realized range rather than clamping (-1, -1) to (0, 0).
                    //    With 4 items on the 500px row (90 + 220 + 90 + 90 + 15 = 505), LinedFlowLayout shrinks
                    //    item 5 slightly (~218px), well above its previous ~121px stretched width.
                    ((Border)items[5]).Width = 220.0;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.IsGreaterThanOrEqual((double)items[5].DesiredSize.Width, 200.0, "Item 5 is measured during zero-viewport relayout.");

                    // 2. Mutate the first realized item while scrollViewport == 0.0.
                    ((Border)items[0]).Width = 180.0;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();

                    // 3. Re-measure with unchanged widths while scrollViewport == 0.0 (reuses oldElementAvailableWidths).
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();

                    // 4. Expand viewport to non-zero height so lines become visible and arranged.
                    scrollPresenter.Height = 400.0;
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    var slot0 = LayoutInformation.GetLayoutSlot((FrameworkElement)items[0]);
                    var slot5 = LayoutInformation.GetLayoutSlot((FrameworkElement)items[5]);
                    Verify.IsGreaterThanOrEqual((double)slot0.Width, 180.0 - 0.5, "Item 0 layout slot reflects its updated width.");
                    Verify.IsGreaterThanOrEqual((double)slot5.Width, 200.0, "Item 5 layout slot reflects its updated width.");

                    for (int i = 0; i < items.Count; i++)
                    {
                        var element = (FrameworkElement)items[i];
                        Verify.IsLessThan(Math.Abs(element.ActualHeight - c_lineHeight), 0.5, $"Item {i} ActualHeight matches LineHeight.");
                        var offset = GetOffset(element, repeater);
                        Verify.IsFalse(double.IsNaN(offset.X) || double.IsNaN(offset.Y), $"Item {i} has finite layout slot.");
                        Verify.IsGreaterThanOrEqual((double)offset.X, -0.5, $"Item {i} X is non-negative.");
                        Verify.IsGreaterThanOrEqual((double)offset.Y, -0.5, $"Item {i} Y is non-negative.");
                    }
                });
            }
            finally
            {
                DetachLayouts();
            }
        }

        // Scenario: scroll a virtualizing ScrollPresenter + ItemsRepeater with LinedFlowLayout so m_firstSizedLineIndex > 0,
        //           collapse viewport height to 0 (setting m_firstFrozenLineIndex = -1 while m_firstSizedLineIndex > 0),
        //           mutate a realized item's width and shift scroll offset while height is 0 (both without and with partial
        //           ItemsInfoRequested sizing), then restore viewport height.
        // Expected: neither the width mutation nor the scroll-offset shift crashes or indexes out-of-bounds line vectors,
        //           and the resized item's arranged layout slot reflects its updated width once the viewport is restored.
        // A failure means: partial pre/post-frozen relayout ran without a valid frozen line anchor when m_firstSizedLineIndex > 0.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayout handles collapsing a scrolled viewport to height 0 with item width and scroll changes.")]
        public void VerifyScrolledViewportCollapseAndWidthChangeDoesNotCrash()
        {
            ObservableCollection<UIElement> items = null;
            ItemsRepeater repeater = null;
            LinedFlowLayout layout = null;
            ScrollPresenter scrollPresenter = null;
            var scrollCompletedEvent = new AutoResetEvent(false);
#if CSWINRT3_0
            global::System.EventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (s, e) => scrollCompletedEvent.Set();
            global::System.EventHandler<LinedFlowLayout, LinedFlowLayoutItemsInfoRequestedEventArgs> itemsInfoHandler = null;
#else
            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (s, e) => scrollCompletedEvent.Set();
            TypedEventHandler<LinedFlowLayout, LinedFlowLayoutItemsInfoRequestedEventArgs> itemsInfoHandler = null;
#endif

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    layout = KeepAlive(new LinedFlowLayout()
                    {
                        ItemsStretch = LinedFlowLayoutItemsStretch.Fill,
                        LineHeight = c_lineHeight,
                        LineSpacing = 5.0,
                        MinItemSpacing = 5.0
                    });

                    items = new ObservableCollection<UIElement>();
                    // 150 items (~44 lines at ~3.45 items/line, ~2415px extent) exceeds GetSizedItemsRectHeight's
                    // 20-line floor (1100px) so scrolling to y=1200 puts m_firstSizedLineIndex strictly > 0.
                    for (int i = 0; i < 150; i++)
                    {
                        items.Add(new Border()
                        {
                            Width = 110.0,
                            MinWidth = 60.0,
                            Height = c_lineHeight
                        });
                    }

                    repeater = new ItemsRepeater()
                    {
                        Layout = layout,
                        ItemsSource = items,
                        HorizontalAlignment = HorizontalAlignment.Stretch,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(repeater);

                    scrollPresenter = new ScrollPresenter()
                    {
                        Content = repeater,
                        ContentOrientation = ScrollingContentOrientation.Vertical,
                        Width = 400.0,
                        Height = 160.0
                    };

                    Content = scrollPresenter;
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                    scrollPresenter.ScrollTo(0.0, 1200.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                Verify.IsTrue(scrollCompletedEvent.WaitOne(DefaultWaitTimeInMS), "Initial ScrollTo completed.");
                SettleLayout();

                Border mutatedItem = null;
                int mutatedIndex = -1;
                bool hasRealizedItems = false;
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(items[0]), "Leading items are virtualized out after scrolling.");

                    // Pick the middle realized item so it sits inside the scrolled range while m_firstSizedLineIndex > 0.
                    var realizedItems = items.Where(e => Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(e) == repeater).Cast<Border>().ToList();
                    Verify.IsGreaterThan(realizedItems.Count, 0, "Found realized items in the scrolled range.");
                    if (realizedItems.Count == 0)
                    {
                        return;
                    }
                    hasRealizedItems = true;
                    mutatedItem = realizedItems[realizedItems.Count / 2];
                    mutatedIndex = items.IndexOf(mutatedItem);

                    // Collapse viewport to 0 while scrolled down (m_firstSizedLineIndex > 0, m_firstFrozenLineIndex == -1).
                    scrollPresenter.Height = 0.0;
                    Content.UpdateLayout();

                    mutatedItem.Width = 240.0;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();

                    // Shift scroll offset while viewport height remains 0 so sized-line bounds shift without a frozen anchor.
                    scrollCompletedEvent.Reset();
                    scrollPresenter.ScrollTo(0.0, 800.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                if (!hasRealizedItems)
                {
                    return;
                }
                Verify.IsTrue(scrollCompletedEvent.WaitOne(DefaultWaitTimeInMS), "Zero-viewport ScrollTo completed.");
                SettleLayout();

                // Also exercise the regular-path partial ItemsInfoRequested branch (m_itemsInfoFirstIndex != -1)
                // when sized-line bounds shift while viewport height is 0.
                int itemsInfoRequestedCount = 0;
                bool partialRangeObserved = false;
                int itemCount = 150;
                int capturedMutatedIndex = mutatedIndex;
                RunOnUIThread.Execute(() =>
                {
                    itemsInfoHandler = (s, args) =>
                    {
                        itemsInfoRequestedCount++;
                        if (args.ItemsRangeRequestedLength < itemCount)
                        {
                            partialRangeObserved = true;
                        }
                        SetAspectRatios(args, idx => idx == capturedMutatedIndex ? 240.0 : 110.0);
                    };
                    layout.ItemsInfoRequested += itemsInfoHandler;
                    layout.InvalidateItemsInfo();
                    Content.UpdateLayout();

                    scrollCompletedEvent.Reset();
                    scrollPresenter.ScrollTo(0.0, 1200.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                Verify.IsTrue(scrollCompletedEvent.WaitOne(DefaultWaitTimeInMS), "Zero-viewport ItemsInfoRequested ScrollTo completed.");
                SettleLayout();
                Verify.IsGreaterThan(itemsInfoRequestedCount, 0, "ItemsInfoRequested fired while viewport height was 0.");
                Verify.IsTrue(partialRangeObserved, "ItemsInfoRequested requested a partial item range.");
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThanOrEqual(layout.RequestedRangeStartIndex, 0, "Partial regular-path items info is active.");
                    Verify.IsLessThan(layout.RequestedRangeLength, itemCount, "LinedFlowLayout stayed on the partial regular path.");
                });

                RunOnUIThread.Execute(() =>
                {
                    // Restore viewport height and bring the mutated item into view to verify its arranged layout slot.
                    scrollPresenter.Height = 160.0;
                    Content.UpdateLayout();
                    repeater.GetOrCreateElement(mutatedIndex).StartBringIntoView(new BringIntoViewOptions { AnimationDesired = false });
                });
                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(repeater, Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(mutatedItem), "Mutated item is realized in the restored viewport.");
                    var slot = LayoutInformation.GetLayoutSlot(mutatedItem);
                    Verify.IsGreaterThanOrEqual((double)slot.Width, 200.0, "Mutated scrolled item layout slot reflects updated width.");
                    Verify.IsLessThan(Math.Abs(slot.Height - c_lineHeight), 0.5, "Mutated scrolled item slot height matches LineHeight.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (layout != null && itemsInfoHandler != null)
                    {
                        layout.ItemsInfoRequested -= itemsInfoHandler;
                    }
                    if (scrollPresenter != null)
                    {
                        scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                    }
                    DetachLayoutsCore();
                });
                scrollCompletedEvent.Dispose();
            }
        }

        // Scenario: run LinedFlowLayout on the regular path (no ItemsInfoRequested handler) with ItemsStretch.Fill
        //           across viewport resizes, an in-place non-relayout measure pass, a realized item width mutation,
        //           scrolling away and back (pruning and re-realizing elements), and a non-virtualizing host.
        // Expected: stretched widths are preserved across non-relayout passes, item desired-width changes still
        //           trigger relayout so the resized item's slot grows, and scrolled/re-realized items lay out cleanly.
        [TestMethod]
        [TestProperty("Description", "Verifies regular-path element width tracking across resize, scroll, item width changes, and non-virtualizing contexts.")]
        public void VerifyRegularPathWidthTrackingAcrossResizeScrollAndItemWidthChange()
        {
            ObservableCollection<UIElement> items = null;
            ItemsRepeater repeater = null;
            LinedFlowLayout layout = null;
            ScrollPresenter scrollPresenter = null;
            LayoutPanel nonVirtPanel = null;
            using var scrollCompletedEvent = new AutoResetEvent(false);
#if CSWINRT3_0
            global::System.EventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (s, e) => scrollCompletedEvent.Set();
#else
            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (s, e) => scrollCompletedEvent.Set();
#endif

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    layout = KeepAlive(new LinedFlowLayout()
                    {
                        ItemsStretch = LinedFlowLayoutItemsStretch.Fill,
                        LineHeight = c_lineHeight,
                        LineSpacing = 5.0,
                        MinItemSpacing = 5.0
                    });

                    items = new ObservableCollection<UIElement>();
                    for (int i = 0; i < 120; i++)
                    {
                        items.Add(new Border()
                        {
                            Width = 70.0 + (i % 5) * 15.0,
                            MinWidth = 40.0,
                            Height = c_lineHeight
                        });
                    }

                    repeater = new ItemsRepeater()
                    {
                        Layout = layout,
                        ItemsSource = items,
                        HorizontalAlignment = HorizontalAlignment.Stretch,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(repeater);

                    scrollPresenter = new ScrollPresenter()
                    {
                        Content = repeater,
                        ContentOrientation = ScrollingContentOrientation.Vertical,
                        Width = 400.0,
                        Height = 160.0
                    };
                    scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                    Content = scrollPresenter;
                });

                SettleLayout();

                double initialSlotWidth = 0.0;
                RunOnUIThread.Execute(() =>
                {
                    var first = (Border)items[0];
                    Verify.AreSame(repeater, Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(first), "Item 0 is realized initially.");
                    initialSlotWidth = LayoutInformation.GetLayoutSlot(first).Width;
                    Verify.IsGreaterThan(initialSlotWidth, 0.0, "Item 0 has positive arranged width.");

                    // Resize viewport wider and back, then trigger an extra non-relayout measure pass.
                    scrollPresenter.Width = 460.0;
                    Content.UpdateLayout();
                    scrollPresenter.Width = 400.0;
                    Content.UpdateLayout();
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    var first = (Border)items[0];
                    double postResizeSlotWidth = LayoutInformation.GetLayoutSlot(first).Width;
                    Verify.IsLessThan(Math.Abs(postResizeSlotWidth - initialSlotWidth), 2.0, "Restored viewport preserves stretched item width.");

                    // Mutate item 0's desired width without resizing viewport so ItemRangesHaveNewDesiredWidths must detect it.
                    first.Width = 220.0;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    var first = (Border)items[0];
                    double mutatedSlotWidth = LayoutInformation.GetLayoutSlot(first).Width;
                    Verify.IsGreaterThan(mutatedSlotWidth, initialSlotWidth + 80.0, "Mutated item desired width triggers relayout and grows arranged slot.");

                    // Scroll down far enough to virtualize out leading items (pruning stale entries), then scroll back to top.
                    scrollCompletedEvent.Reset();
                    scrollPresenter.ScrollTo(0.0, 900.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });

                Verify.IsTrue(scrollCompletedEvent.WaitOne(TimeSpan.FromSeconds(10)), "Downward ScrollTo completed.");
                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(items[0]), "Item 0 is virtualized out when scrolled down.");

                    scrollCompletedEvent.Reset();
                    scrollPresenter.ScrollTo(0.0, 0.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });

                Verify.IsTrue(scrollCompletedEvent.WaitOne(TimeSpan.FromSeconds(10)), "Return ScrollTo completed.");
                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    var first = (Border)items[0];
                    Verify.AreSame(repeater, Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(first), "Item 0 is re-realized after scrolling back.");
                    double reRealizedSlotWidth = LayoutInformation.GetLayoutSlot(first).Width;
                    Verify.IsGreaterThan(reRealizedSlotWidth, initialSlotWidth + 80.0, "Re-realized item keeps its updated desired width.");

                    // Detach and reattach the measured virtualizing layout at the same viewport width with an oversized item
                    // to verify stale line state does not skip relayout and leave re-realized items unconstrained.
                    first.Width = 500.0;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    var first = (Border)items[0];
                    Verify.IsLessThanOrEqual((double)first.DesiredSize.Width, 401.0, "Oversized item is constrained to viewport width before detach.");

                    repeater.Layout = null;
                    Content.UpdateLayout();
                    repeater.Layout = layout;
                    Content.UpdateLayout();
                });

                SettleLayout();

                RunOnUIThread.Execute(() =>
                {
                    var first = (Border)items[0];
                    Verify.AreSame(repeater, Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(first), "Item 0 is realized after reattach.");
                    Verify.IsLessThanOrEqual((double)first.DesiredSize.Width, 401.0, "Oversized item remains constrained to viewport width after detach and reattach.");

                    // Also verify a true non-virtualizing host (LayoutPanel -> LayoutContextAdapter with infinite RealizationRect).
                    var nonVirtLayout = KeepAlive(new LinedFlowLayout() { ItemsStretch = LinedFlowLayoutItemsStretch.Fill, LineHeight = c_lineHeight, MinItemSpacing = 5.0 });
                    var nonVirtItems = CreateItems(new double[] { 80.0, 120.0, 100.0 });
                    nonVirtPanel = new LayoutPanel()
                    {
                        Layout = nonVirtLayout,
                        Width = 350.0,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    foreach (var item in nonVirtItems)
                    {
                        nonVirtPanel.Children.Add(item);
                    }
                    Content = nonVirtPanel;
                    Content.UpdateLayout();

                    for (int i = 0; i < nonVirtItems.Count; i++)
                    {
                        var offset = GetOffset(nonVirtItems[i], nonVirtPanel);
                        Verify.IsGreaterThanOrEqual((double)offset.X, 0.0, $"Non-virtualizing item {i} arranged.");
                    }

                    // Re-measure on the non-virtualizing host after mutating an item's width.
                    ((Border)nonVirtItems[0]).Width = 200.0;
                    nonVirtPanel.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.IsGreaterThan((double)LayoutInformation.GetLayoutSlot((FrameworkElement)nonVirtItems[0]).Width, 150.0, "Non-virtualizing item width change triggers relayout.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (scrollPresenter != null)
                    {
                        scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                    }
                    if (nonVirtPanel != null)
                    {
                        nonVirtPanel.Layout = null;
                    }
                    DetachLayoutsCore();
                });
                IdleSynchronizer.Wait();
            }
        }

        // ---------------------------------------------------------------------------------------------------------------
        // LayoutsTestHooks, DBG diagnostics, items info validation, non-virtualizing hosting and scrolling
        // scenarios of LinedFlowLayout.
        // ---------------------------------------------------------------------------------------------------------------

        // Scenario: read and write the forced average aspect ratio, forced items-per-line divider and forced wrap
        //           multiplier test hooks of a laid out LinedFlowLayout (500/520px lines of 100px items, line height 50).
        // Expected: all hooks default to 0 and round-trip their value; changing a value invalidates the layout once
        //           (InvalidateLayoutCall), setting the same value does not; a forced aspect ratio a gives
        //           (width + MinItemSpacing) / (a * ActualLineHeight + MinItemSpacing) raw items per line; the snapped value
        //           is the power of the forced divider (1.1 by default) closest to the raw value, below or above it (a forced
        //           divider of 1.5 snaps a raw 3.0 up to 1.5^3 = 3.375); resetting restores the natural values; another layout
        //           instance is not affected. In DBG builds (verbose LinedFlowLayout logging) SnapToPower reports the divider
        //           and its logarithms while the 1.5 divider is forced, and not with the default 1.1.
        // A failure means: test pages and tools that force these values would see layouts that ignore them or leak them.
        [TestMethod]
        [TestProperty("Description", "Verifies the LinedFlowLayout forced average aspect ratio / items-per-line divider / wrap multiplier test hooks: defaults, round trip, invalidation and their effect on the raw and snapped average items per line.")]
        public void VerifyForcedAverageTestHooksDriveItemsPerLine()
        {
            LinedFlowLayout linedFlowLayout = null;
            var invalidations = new List<global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger>();
            ObjectLayoutsTestHooksLinedFlowLayoutInvalidatedHandler onInvalidated = (sender, args) =>
            {
                if (sender == (object)linedFlowLayout)
                {
                    invalidations.Add(args.InvalidationTrigger);
                }
            };
            Func<int> layoutCallCount = () => invalidations.Count(t => t == global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger.InvalidateLayoutCall);
            MethodTraceCapture snapCapture = null;
            bool isDebugBuild = false;

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    CreateRepeater(itemWidths: Enumerable.Repeat(100.0, 40), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                    LayoutsTestHooks.LinedFlowLayoutInvalidated += onInvalidated;
                    Verify.AreEqual(0.0, LayoutsTestHooks.GetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout), "No forced aspect ratio by default.");
                    Verify.AreEqual(0.0, LayoutsTestHooks.GetLinedFlowLayoutForcedAverageItemsPerLineDivider(linedFlowLayout), "No forced divider by default.");
                    Verify.AreEqual(0.0, LayoutsTestHooks.GetLinedFlowLayoutForcedWrapMultiplier(linedFlowLayout), "No forced wrap multiplier by default.");
                });

                SettleLayoutGuarded();

                RunGuarded("Natural averages", () =>
                {
                    VerifyAverageItemsPerLine(linedFlowLayout, expectedRaw: 520.0 / 100.0, power: 1.1, context: "Natural");

                    int before = layoutCallCount();
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout, 4.0);
                    Verify.AreEqual(4.0, LayoutsTestHooks.GetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout));
                    Verify.AreEqual(before + 1, layoutCallCount(), "Forcing a new aspect ratio invalidates the layout.");
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout, 4.0);
                    Verify.AreEqual(before + 1, layoutCallCount(), "Forcing the same aspect ratio again does not invalidate the layout.");

                    var otherLayout = new LinedFlowLayout();
                    Verify.AreEqual(0.0, LayoutsTestHooks.GetLinedFlowLayoutForcedAverageItemAspectRatio(otherLayout), "Another layout is not affected.");
                });

                SettleLayoutGuarded();

                RunGuarded("Forced aspect ratio", () =>
                {
                    // 520 / (4.0 * 50) = 2.6 items per line.
                    VerifyAverageItemsPerLine(linedFlowLayout, expectedRaw: 2.6, power: 1.1, context: "Forced aspect ratio 4");

                    // Capture the SnapToPower diagnostics of the layout passes with the forced divider.
                    snapCapture = new MethodTraceCapture("SnapToPower");

                    int before = layoutCallCount();
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemsPerLineDivider(linedFlowLayout, 1.5);
                    Verify.AreEqual(1.5, LayoutsTestHooks.GetLinedFlowLayoutForcedAverageItemsPerLineDivider(linedFlowLayout));
                    Verify.AreEqual(before + 1, layoutCallCount(), "Forcing a new divider invalidates the layout.");
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemsPerLineDivider(linedFlowLayout, 1.5);
                    Verify.AreEqual(before + 1, layoutCallCount(), "Forcing the same divider again does not invalidate the layout.");
                });

                SettleLayoutGuarded();

                RunGuarded("Forced divider", () =>
                {
                    // 2.6 lies between 1.5^2 = 2.25 and 1.5^3 = 3.375; 2.25 is the closest power.
                    VerifyAverageItemsPerLine(linedFlowLayout, expectedRaw: 2.6, power: 1.5, context: "Forced divider 1.5");
                    Verify.IsLessThan(Math.Abs(LayoutsTestHooks.GetLinedFlowLayoutSnappedAverageItemsPerLine(linedFlowLayout) - 2.25), 1e-9, "Snapped down to 1.5^2.");
                    VerifySnapToPowerDiagnostics(snapCapture, isDebugBuild, expectDividerDiagnostics: true, context: "Forced divider 1.5");

                    // 520 / (52/15 * 50) = 3.0 items per line, which lies closer to 1.5^3 = 3.375 than to 1.5^2 = 2.25.
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout, 52.0 / 15.0);
                });

                SettleLayoutGuarded();

                RunGuarded("Forced divider, upward snap", () =>
                {
                    VerifyAverageItemsPerLine(linedFlowLayout, expectedRaw: 3.0, power: 1.5, context: "Forced divider 1.5, raw 3.0");
                    Verify.IsLessThan(Math.Abs(LayoutsTestHooks.GetLinedFlowLayoutSnappedAverageItemsPerLine(linedFlowLayout) - 3.375), 1e-9, "Snapped up to 1.5^3.");

                    int before = layoutCallCount();
                    LayoutsTestHooks.SetLinedFlowLayoutForcedWrapMultiplier(linedFlowLayout, 2.5);
                    Verify.AreEqual(2.5, LayoutsTestHooks.GetLinedFlowLayoutForcedWrapMultiplier(linedFlowLayout));
                    Verify.AreEqual(before + 1, layoutCallCount(), "Forcing a new wrap multiplier invalidates the layout.");
                    LayoutsTestHooks.SetLinedFlowLayoutForcedWrapMultiplier(linedFlowLayout, 2.5);
                    Verify.AreEqual(before + 1, layoutCallCount(), "Forcing the same wrap multiplier again does not invalidate the layout.");

                    snapCapture.Clear();
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout, 0.0);
                    LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemsPerLineDivider(linedFlowLayout, 0.0);
                    LayoutsTestHooks.SetLinedFlowLayoutForcedWrapMultiplier(linedFlowLayout, 0.0);
                    Verify.AreEqual(before + 4, layoutCallCount(), "Each reset invalidates the layout.");
                });

                SettleLayoutGuarded();

                RunGuarded("Reset", () =>
                {
                    try
                    {
                        VerifySnapToPowerDiagnostics(snapCapture, isDebugBuild, expectDividerDiagnostics: false, context: "Default divider 1.1");
                    }
                    finally
                    {
                        snapCapture.Stop();
                    }
                    VerifyAverageItemsPerLine(linedFlowLayout, expectedRaw: 520.0 / 100.0, power: 1.1, context: "After reset");
                    for (int i = 0; i < 40; i++)
                    {
                        Verify.IsNotNull(_repeaters[0].TryGetElement(i), $"Item {i} is realized.");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    snapCapture?.Stop();
                    LayoutsTestHooks.LinedFlowLayoutInvalidated -= onInvalidated;
                    if (linedFlowLayout != null)
                    {
                        LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemAspectRatio(linedFlowLayout, 0.0);
                        LayoutsTestHooks.SetLinedFlowLayoutForcedAverageItemsPerLineDivider(linedFlowLayout, 0.0);
                        LayoutsTestHooks.SetLinedFlowLayoutForcedWrapMultiplier(linedFlowLayout, 0.0);
                    }
                });
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: read the realized and frozen item range test hooks of a detached LinedFlowLayout and of one laid out in
        //           a 275px high ScrollViewer (300 items of 100px, 520px lines, no cache), at the top and after scrolling.
        // Expected: a detached layout reports -1 everywhere; once laid out, the realized range is exactly the contiguous
        //           set of realized elements, and the frozen range is a run of whole lines inside the realized range that
        //           contains every displayed line (it starts on or before the first displayed line and ends on or after the
        //           last, partially, displayed line). How many extra lines are frozen around the viewport is a private
        //           tuning (c_frozenLinesRatio) and is not asserted.
        // A failure means: tools and tests relying on these hooks would read wrong realized/frozen ranges.
        [TestMethod]
        [TestProperty("Description", "Verifies the LinedFlowLayout realized and frozen item index test hooks on a detached layout, at the top of a ScrollViewer and after scrolling.")]
        public void VerifyRealizedAndFrozenItemRangeTestHooks()
        {
            const int itemCount = 300;
            const double viewportHeight = 275.0;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);

            try
            {
                RunGuarded("Create", () =>
                {
                    var detached = new LinedFlowLayout();
                    Verify.AreEqual(-1, LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(detached), "Detached: no first realized item.");
                    Verify.AreEqual(-1, LayoutsTestHooks.GetLayoutLastRealizedItemIndex(detached), "Detached: no last realized item.");
                    Verify.AreEqual(-1, LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(detached), "Detached: no first frozen item.");
                    Verify.AreEqual(-1, LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(detached), "Detached: no last frozen item.");

                    repeater = CreateScrollingRepeater(Enumerable.Repeat(100.0, itemCount), 520.0, viewportHeight, viewChanged, out linedFlowLayout, out scrollViewer);
                    repeater.VerticalCacheLength = 0.0;
                });

                SettleLayoutGuarded();

                RunGuarded("At the top", () =>
                {
                    VerifyRealizedRangeHooks(repeater, linedFlowLayout, itemCount);
                    VerifyFrozenRangeHooks(repeater, linedFlowLayout, itemCount, scrollOffset: 0.0, viewportHeight: viewportHeight);
                    Verify.AreEqual(0, LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(linedFlowLayout), "At the top, item 0 is the first frozen item.");
                    viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, 1000, null, disableAnimation: true));
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling.");
                SettleLayoutGuarded();

                RunGuarded("Scrolled", () =>
                {
                    Verify.IsLessThan(Math.Abs(scrollViewer.VerticalOffset - 1000.0), 0.5, "Scrolled to 1000.");
                    VerifyRealizedRangeHooks(repeater, linedFlowLayout, itemCount);
                    Verify.IsGreaterThan(LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout), 0, "Item 0 is no longer realized.");
                    VerifyFrozenRangeHooks(repeater, linedFlowLayout, itemCount, scrollOffset: 1000.0, viewportHeight: viewportHeight);
                });
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: on 23 items of 100px in 520px lines (regular path), lock the first and third item of the second line,
        //           then, on a fresh layout, lock them in the opposite order; also lock an item between them again.
        // Expected: both calls return the second line; the item between them is locked to the same line too; the
        //           LinedFlowLayoutItemLocked test hook reports the locks in order (A, A+1..B-1, B) or (B, B-1..A+1, A);
        //           GetLinedFlowLayoutLineIndex reports the locked line for all of them; locking an already locked item
        //           returns its line without reporting a new lock; the items stay on that line after a new layout pass.
        // A failure means: an item squeezed between two items locked on one line could move to another line, breaking
        //                  apps that keep items on lines (e.g. ItemsView bring-into-view).
        [TestMethod]
        [TestProperty("Description", "Verifies LockItemToLine for two items of one line, in both orders, also locks the items between them, as reported by the LinedFlowLayoutItemLocked and GetLinedFlowLayoutLineIndex test hooks.")]
        public void VerifyLockingTwoItemsOnOneLineLocksItemsBetween()
        {
            var locks = new List<Tuple<int, int>>();
            LinedFlowLayout linedFlowLayout = null;
            ObjectLayoutsTestHooksLinedFlowLayoutItemLockedHandler onItemLocked = (sender, args) =>
            {
                if (sender == (object)linedFlowLayout)
                {
                    locks.Add(Tuple.Create(args.ItemIndex, args.LineIndex));
                }
            };

            try
            {
                RunOnUIThread.Execute(() => LayoutsTestHooks.LinedFlowLayoutItemLocked += onItemLocked);

                foreach (bool ascending in new bool[] { true, false })
                {
                    ItemsRepeater repeater = null;
                    int itemsUnlockedCount = 0;
                    locks.Clear();

                    RunGuarded("Create", () =>
                    {
                        repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, 23), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                        AddItemsUnlockedHandler(linedFlowLayout, () => itemsUnlockedCount++);
                    });

                    SettleLayoutGuarded();

                    int a = -1, b = -1, line = -1;
                    RunGuarded("Lock", () =>
                    {
                        var lineOfItem = GetLineOfItems(repeater, 23, c_lineHeight);
                        line = 1;
                        var itemsOnLine = Enumerable.Range(0, 23).Where(i => lineOfItem[i] == line).ToList();
                        Log.Comment($"ascending={ascending}; items on line {line}: {string.Join(",", itemsOnLine)}");
                        Verify.IsGreaterThanOrEqual(itemsOnLine.Count, 3, "The second line holds at least three items.");
                        a = itemsOnLine[0];
                        b = itemsOnLine[2];

                        Verify.AreEqual(line, linedFlowLayout.LockItemToLine(ascending ? a : b));
                        Verify.AreEqual(line, linedFlowLayout.LockItemToLine(ascending ? b : a));

                        var expected = new List<int>();
                        if (ascending)
                        {
                            expected.AddRange(Enumerable.Range(a, b - a + 1));
                        }
                        else
                        {
                            expected.Add(b);
                            expected.AddRange(Enumerable.Range(a + 1, b - a - 1).Reverse());
                            expected.Add(a);
                        }
                        Log.Comment("Locks reported: " + string.Join(" ", locks.Select(l => $"{l.Item1}->{l.Item2}")));
                        Verify.AreEqual(string.Join(",", expected), string.Join(",", locks.Select(l => l.Item1)), "Locked items and their order.");
                        Verify.IsTrue(locks.All(l => l.Item2 == line), "All of them are locked to the same line.");

                        for (int i = a; i <= b; i++)
                        {
                            Verify.AreEqual(line, LayoutsTestHooks.GetLinedFlowLayoutLineIndex(linedFlowLayout, i), $"GetLinedFlowLayoutLineIndex({i})");
                        }

                        int lockCount = locks.Count;
                        Verify.AreEqual(line, linedFlowLayout.LockItemToLine(a + 1), "Locking the squeezed item returns its locked line.");
                        Verify.AreEqual(lockCount, locks.Count, "An already locked item is not reported again.");

                        repeater.InvalidateMeasure();
                    });

                    SettleLayoutGuarded();

                    RunGuarded("After relayout", () =>
                    {
                        Verify.AreEqual(0, itemsUnlockedCount, "Nothing unlocked the items.");
                        var lineOfItem = GetLineOfItems(repeater, 23, c_lineHeight);
                        for (int i = a; i <= b; i++)
                        {
                            Verify.AreEqual(line, lineOfItem[i], $"Item {i} stays on its locked line.");
                        }
                        DetachLayoutsCore();
                        Verify.AreEqual(1, itemsUnlockedCount, "Detaching the layout unlocks the items.");
                    });
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => LayoutsTestHooks.LinedFlowLayoutItemLocked -= onItemLocked);
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 1000 items of 100px in 520px lines inside a 300px ScrollViewer (regular path, at the top). Lock item
        //           600, which is far outside the realized range, then scroll it into view.
        // Expected: LockItemToLine returns the line derived from the snapped average items per line (600 / average,
        //           truncated); the test hooks report that lock; locking again returns the same line without a new lock;
        //           once scrolled into view, item 600 is displayed on that line and nothing was unlocked.
        // A failure means: bring-into-view of a far item (which locks the item first) would scroll to the wrong line.
        [TestMethod]
        [TestProperty("Description", "Verifies LockItemToLine for an item outside the realized range uses the average items per line, and that the item is displayed on that line once scrolled into view.")]
        public void VerifyLockItemToLineBeyondRealizedRangeUsesAverageItemsPerLine()
        {
            const int itemCount = 1000;
            const int farItem = 600;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            var locks = new List<Tuple<int, int>>();
            int itemsUnlockedCount = 0;
            int lockedLine = -1;
            ObjectLayoutsTestHooksLinedFlowLayoutItemLockedHandler onItemLocked = (sender, args) =>
            {
                if (sender == (object)linedFlowLayout)
                {
                    locks.Add(Tuple.Create(args.ItemIndex, args.LineIndex));
                }
            };

            try
            {
                RunGuarded("Create", () =>
                {
                    repeater = CreateScrollingRepeater(Enumerable.Repeat(100.0, itemCount), 520.0, 300.0, viewChanged, out linedFlowLayout, out scrollViewer);
                    AddItemsUnlockedHandler(linedFlowLayout, () => itemsUnlockedCount++);
                    LayoutsTestHooks.LinedFlowLayoutItemLocked += onItemLocked;
                });

                SettleLayoutGuarded();

                RunGuarded("Lock", () =>
                {
                    Verify.IsNull(repeater.TryGetElement(farItem), "The far item is not realized.");
                    Verify.IsLessThan(LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(linedFlowLayout), farItem, "The far item is not frozen.");
                    double snapped = LayoutsTestHooks.GetLinedFlowLayoutSnappedAverageItemsPerLine(linedFlowLayout);
                    int expectedLine = (int)(farItem / snapped);
                    Log.Comment($"Snapped average items per line {snapped}; expected line {expectedLine}.");
                    Verify.IsGreaterThanOrEqual(snapped, 1.0);

                    lockedLine = linedFlowLayout.LockItemToLine(farItem);
                    Verify.AreEqual(expectedLine, lockedLine, "The far item is locked to the line given by the average items per line.");
                    Verify.AreEqual(1, locks.Count, "One lock is reported.");
                    Verify.AreEqual(farItem, locks[0].Item1);
                    Verify.AreEqual(lockedLine, locks[0].Item2);
                    Verify.AreEqual(lockedLine, LayoutsTestHooks.GetLinedFlowLayoutLineIndex(linedFlowLayout, farItem), "The line index hook reports the locked line.");
                    Verify.AreEqual(lockedLine, linedFlowLayout.LockItemToLine(farItem), "Locking again returns the same line.");
                    Verify.AreEqual(1, locks.Count, "Locking again is not reported as a new lock.");

                    viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, Math.Max(0.0, lockedLine * c_lineHeight - 100.0), null, disableAnimation: true));
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling.");
                SettleLayoutGuardedUntil(() => repeater.TryGetElement(farItem) != null);

                RunGuarded("Displayed", () =>
                {
                    var element = repeater.TryGetElement(farItem);
                    Verify.IsNotNull(element, "The far item is realized once scrolled into view.");
                    var offset = GetOffset(element, repeater);
                    Log.Comment($"Item {farItem}: Y={offset.Y}");
                    Verify.IsLessThan((double)(Math.Abs(offset.Y - lockedLine * c_lineHeight)), 1.0, "The far item is displayed on its locked line.");
                    Verify.AreEqual(0, itemsUnlockedCount, "Scrolling does not unlock the item.");
                    Verify.AreEqual(lockedLine, linedFlowLayout.LockItemToLine(farItem));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => LayoutsTestHooks.LinedFlowLayoutItemLocked -= onItemLocked);
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: lay out two identical repeaters (regular path, ItemsStretch=Fill with fixed-width items) side by side,
        //           one with the DBG log item index test hook set to item 7 before its first layout pass; then narrow both
        //           repeaters and invalidate their measure. LinedFlowLayout debug output and logging are on.
        // Expected: the log item index does not change any item position or width in any pass; in DBG builds the logged
        //           layout emits diagnostics naming item 7, and the other layout
        //           emits none for its items.
        // A failure means: enabling per-item layout diagnostics would change the layout, or the diagnostics would report
        //                  another item than the one requested.
        [TestMethod]
        [TestProperty("Description", "Verifies the LinedFlowLayout log item index diagnostics on the regular path (with stretched fixed-width items) report the requested item and do not change the layout.")]
        public void VerifyLogItemIndexDiagnosticsKeepRegularPathLayout()
        {
            VerifyLogItemIndexDiagnosticsKeepLayout(useItemsInfo: false);
        }

        // Scenario: same as VerifyLogItemIndexDiagnosticsKeepRegularPathLayout on the fast path: an ItemsInfoRequested
        //           handler supplies the aspect ratios of every item.
        // Expected: same as the regular path; the requested range stays the whole collection.
        // A failure means: same as the regular path, for apps that supply items info.
        [TestMethod]
        [TestProperty("Description", "Verifies the LinedFlowLayout log item index diagnostics on the fast path (all items info supplied) report the requested item and do not change the layout.")]
        public void VerifyLogItemIndexDiagnosticsKeepFastPathLayout()
        {
            VerifyLogItemIndexDiagnosticsKeepLayout(useItemsInfo: true);
        }

        private void VerifyLogItemIndexDiagnosticsKeepLayout(bool useItemsInfo)
        {
            const int itemCount = 25;
            const int loggedItem = 7;
            Func<int, double> widthOf = (i) => 60.0 + (i % 4) * 30.0;
            ItemsRepeater referenceRepeater = null, loggedRepeater = null;
            LinedFlowLayout referenceLayout = null, loggedLayout = null;
            bool isDebugBuild = false;
            var logged = new List<Tuple<object, string>>();
            ObjectMUXControlsTestHooksLoggingMessageHandler onLoggingMessage = (sender, args) =>
            {
                if (args.Message.Contains("(logItemIndexDbg, "))
                {
                    logged.Add(Tuple.Create(sender, args.Message));
                }
            };

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    Log.Comment($"DBG build: {isDebugBuild}, useItemsInfo: {useItemsInfo}");
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.LoggingMessage += onLoggingMessage;

                    var panel = new StackPanel() { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Top, HorizontalAlignment = HorizontalAlignment.Left };
                    foreach (bool isLogged in new bool[] { false, true })
                    {
                        var layout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight, ItemsStretch = LinedFlowLayoutItemsStretch.Fill, MinItemSpacing = 4.0 });
                        if (useItemsInfo)
                        {
                            AddGuardedItemsInfoRequested(layout, args =>
                            {
                                args.ItemsRangeStartIndex = 0;
                                args.SetDesiredAspectRatios(Enumerable.Range(0, itemCount).Select(i => widthOf(i) / c_lineHeight).ToArray());
                            });
                        }
                        if (isLogged)
                        {
                            Verify.AreEqual(-1, LayoutsTestHooks.GetLayoutLogItemIndex(layout), "The log item index is off by default.");
                            LayoutsTestHooks.SetLayoutLogItemIndex(layout, loggedItem);
                            Verify.AreEqual(loggedItem, LayoutsTestHooks.GetLayoutLogItemIndex(layout));
                        }
                        var repeater = new ItemsRepeater() {
                            Layout = layout,
                            ItemsSource = CreateItems(Enumerable.Range(0, itemCount).Select(widthOf)),
                            Width = 430.0,
                            VerticalAlignment = VerticalAlignment.Top
                        };
                        _repeaters.Add(repeater);
                        panel.Children.Add(repeater);
                        if (isLogged)
                        {
                            loggedLayout = layout;
                            loggedRepeater = repeater;
                        }
                        else
                        {
                            referenceLayout = layout;
                            referenceRepeater = repeater;
                        }
                    }
                    Content = panel;
                });

                SettleLayoutGuarded();
                RunGuarded("First layout", () => VerifySameItemRects(referenceRepeater, loggedRepeater, itemCount, "First layout"));

                RunGuarded("Narrow", () =>
                {
                    referenceRepeater.Width = 380.0;
                    loggedRepeater.Width = 380.0;
                });
                SettleLayoutGuarded();
                RunGuarded("Narrowed", () =>
                {
                    VerifySameItemRects(referenceRepeater, loggedRepeater, itemCount, "Narrowed");
                    referenceRepeater.InvalidateMeasure();
                    loggedRepeater.InvalidateMeasure();
                });
                SettleLayoutGuarded();
                VerifyNoHandlerFailure("ItemsInfoRequested handlers");

                RunGuarded("Verify", () =>
                {
                    VerifySameItemRects(referenceRepeater, loggedRepeater, itemCount, "Re-measured");
                    if (useItemsInfo)
                    {
                        Verify.AreEqual(0, loggedLayout.RequestedRangeStartIndex, "Fast path: the whole collection is the requested range.");
                        Verify.AreEqual(itemCount, loggedLayout.RequestedRangeLength);
                    }

                    Log.Comment($"{logged.Count} log item index diagnostics.");
                    if (isDebugBuild)
                    {
                        Verify.IsGreaterThan(logged.Count, 0, "The logged layout emits diagnostics for its log item index.");
                        Verify.IsTrue(logged.All(l => l.Item2.Contains($"(logItemIndexDbg, {loggedItem})")), "Every diagnostic names the requested item.");
                        Verify.IsFalse(logged.Any(l => object.ReferenceEquals(l.Item1, referenceLayout)), "The layout without a log item index emits none.");
                    }
                    else
                    {
                        Verify.AreEqual(0, logged.Count, "Release builds emit no log item index diagnostics.");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    MUXControlsTestHooks.LoggingMessage -= onLoggingMessage;
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    if (loggedLayout != null)
                    {
                        LayoutsTestHooks.SetLayoutLogItemIndex(loggedLayout, -1);
                    }
                });
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 25 items of 100px in 520px lines with an ItemsInfoRequested handler supplying every aspect ratio (fast
        //           path); switch the IsFastPathSupported test hook off, set the same value again and switch it back on, all
        //           before the next layout pass; then let the layout run.
        // Expected: the hook defaults to true and round-trips; each change invalidates the layout once (setting the same
        //           value does not); switching it off immediately discards the fast-path items info (requested range -1/0),
        //           and switching it back on does not bring that info back before the next layout pass; the next pass
        //           requests the whole collection again (fast path) and places every item where it was.
        //           No layout pass runs while the hook is off: a regular-path layout of this fixture hits chk asserts
        //           (PC-LFL-REGULAR-PATH-FULL-ITEMS-INFO, PC-LFL-FASTPATH-TOGGLE-ARRANGE).
        // A failure means: tests that force the regular path through this hook would keep using stale fast-path info.
        [TestMethod]
        [TestProperty("Description", "Verifies the LinedFlowLayout IsFastPathSupported test hook: round trip, invalidation, discarding the fast-path items info and the fast path being requested again afterwards.")]
        public void VerifyIsFastPathSupportedTestHookDiscardsFastPathItemsInfo()
        {
            // 25 items of 100px in 520px lines: five full lines on either path.
            const int itemCount = 25;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            Dictionary<int, Rect> fastPathRects = null;
            var invalidations = new List<global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger>();
            ObjectLayoutsTestHooksLinedFlowLayoutInvalidatedHandler onInvalidated = (sender, args) =>
            {
                if (sender == (object)linedFlowLayout)
                {
                    invalidations.Add(args.InvalidationTrigger);
                }
            };
            Func<int> layoutCallCount = () => invalidations.Count(t => t == global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger.InvalidateLayoutCall);

            try
            {
                RunGuarded("Create", () =>
                {
                    repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, itemCount), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                    AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                    {
                        args.ItemsRangeStartIndex = 0;
                        args.SetDesiredAspectRatios(Enumerable.Repeat(100.0 / c_lineHeight, itemCount).ToArray());
                    });
                    LayoutsTestHooks.LinedFlowLayoutInvalidated += onInvalidated;
                    Verify.IsTrue(LayoutsTestHooks.GetLinedFlowLayoutIsFastPathSupported(linedFlowLayout), "The fast path is supported by default.");
                });

                SettleLayoutGuarded();

                RunGuarded("Fast path", () =>
                {
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex, "Fast path: requested range starts at 0.");
                    Verify.AreEqual(itemCount, linedFlowLayout.RequestedRangeLength, "Fast path: the whole collection is requested.");
                    fastPathRects = GetItemRects(repeater, itemCount);
                    Verify.AreEqual(itemCount, fastPathRects.Count, "All items are realized.");

                    // The hook is switched off and back on within this callback, and the observations are verified only once
                    // it is on again: no layout pass may run while it is off (PC-LFL-FASTPATH-TOGGLE-ARRANGE), even if a
                    // check fails.
                    int before = layoutCallCount();
                    bool readBackOff = true;
                    int callsAfterOff = -1, callsAfterSameValue = -1;
                    int startAfterOff = int.MinValue, lengthAfterOff = int.MinValue;
                    try
                    {
                        LayoutsTestHooks.SetLinedFlowLayoutIsFastPathSupported(linedFlowLayout, false);
                        readBackOff = LayoutsTestHooks.GetLinedFlowLayoutIsFastPathSupported(linedFlowLayout);
                        callsAfterOff = layoutCallCount();
                        startAfterOff = linedFlowLayout.RequestedRangeStartIndex;
                        lengthAfterOff = linedFlowLayout.RequestedRangeLength;
                        LayoutsTestHooks.SetLinedFlowLayoutIsFastPathSupported(linedFlowLayout, false);
                        callsAfterSameValue = layoutCallCount();
                    }
                    finally
                    {
                        LayoutsTestHooks.SetLinedFlowLayoutIsFastPathSupported(linedFlowLayout, true);
                    }

                    Verify.IsFalse(readBackOff, "The hook reads back false once switched off.");
                    Verify.AreEqual(before + 1, callsAfterOff, "Switching the fast path off invalidates the layout.");
                    Verify.AreEqual(-1, startAfterOff, "The fast-path items info is discarded right away.");
                    Verify.AreEqual(0, lengthAfterOff, "The fast-path items info is discarded right away.");
                    Verify.AreEqual(before + 1, callsAfterSameValue, "Setting the same value does not invalidate the layout.");
                    Verify.IsTrue(LayoutsTestHooks.GetLinedFlowLayoutIsFastPathSupported(linedFlowLayout));
                    Verify.AreEqual(before + 2, layoutCallCount(), "Switching the fast path back on invalidates the layout.");
                    Verify.AreEqual(-1, linedFlowLayout.RequestedRangeStartIndex, "The discarded items info is not restored before the next layout pass.");
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeLength, "The discarded items info is not restored before the next layout pass.");
                });

                SettleLayoutGuarded();
                VerifyNoHandlerFailure("ItemsInfoRequested handler");

                RunGuarded("Fast path again", () =>
                {
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex, "The fast path is used again.");
                    Verify.AreEqual(itemCount, linedFlowLayout.RequestedRangeLength);
                    VerifyRects(fastPathRects, GetItemRects(repeater, itemCount), "Fast path again");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    LayoutsTestHooks.LinedFlowLayoutInvalidated -= onInvalidated;
                    if (linedFlowLayout != null)
                    {
                        LayoutsTestHooks.SetLinedFlowLayoutIsFastPathSupported(linedFlowLayout, true);
                    }
                });
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 600 items of 100px in 520px lines inside a 300px ScrollViewer, scrolled to 3000px; in the first
        //           ItemsInfoRequested call whose requested range starts at index 2 or more (S, length L), make invalid
        //           calls on the event args: ItemsRangeStartIndex = -1 and S+1, an array of L-1 ratios, an array of L
        //           ratios after decreasing the start to S-1, decreasing the start to S-2 after L+1 ratios were given, and
        //           a min-width array of another length. Valid info is supplied in every call.
        // Expected: each invalid call fails with E_INVALIDARG and leaves ItemsRangeStartIndex unchanged; the valid calls
        //           in between succeed (setting the unchanged start S, decreasing the start to S-1, then L+1 ratios, then
        //           setting S-1 again, which exactly covers the requested range: (S-1) + (L+1) == S + L); the layout
        //           completes and the visible items are realized on lines.
        // A failure means: apps could supply sizing info that does not cover the requested items, and LinedFlowLayout
        //                  would size items with wrong or missing aspect ratios.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayoutItemsInfoRequestedEventArgs rejects invalid ItemsRangeStartIndex values and array lengths with E_INVALIDARG without changing its state, for an ItemsRepeater scrolled so that the requested range does not start at 0.")]
        public void VerifyItemsInfoRequestedArgsRejectInvalidRanges()
        {
            const int itemCount = 600;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            bool validated = false;
            var results = new List<string>();
            int requestedStart = -1, requestedLength = -1;

            try
            {
                RunGuarded("Create", () =>
                {
                    repeater = CreateScrollingRepeater(Enumerable.Repeat(100.0, itemCount), 520.0, 300.0, viewChanged, out linedFlowLayout, out scrollViewer);
                    AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                    {
                        int start = args.ItemsRangeStartIndex;
                        int length = args.ItemsRangeRequestedLength;
                        if (!validated && start >= 2 && length >= 2)
                        {
                            validated = true;
                            requestedStart = start;
                            requestedLength = length;
                            ValidateItemsInfoRequestedArgs(args, start, length, results);
                        }
                        else
                        {
                            SetAspectRatios(args, i => 100.0);
                        }
                    });
                });

                SettleLayoutGuarded();

                RunGuarded("Scroll", () => { viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, 3000, null, disableAnimation: true)); });
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling.");
                SettleLayoutGuardedUntil(() => validated);
                VerifyNoHandlerFailure("ItemsInfoRequested handler");

                RunGuarded("Verify", () =>
                {
                    Verify.IsTrue(validated, "ItemsInfoRequested was raised with a requested range starting at 2 or more.");
                    Log.Comment($"Requested range: start {requestedStart}, length {requestedLength}");
                    foreach (var result in results)
                    {
                        Log.Comment(result);
                    }
                    Verify.AreEqual(
                        "requestedLength=L|start=-1:E_INVALIDARG start=S|start=S+1:E_INVALIDARG start=S|start=S:OK start=S|ratios[L-1]:E_INVALIDARG start=S|start=S-1:OK start=S-1|ratios[L]:E_INVALIDARG start=S-1|ratios[L+1]:OK start=S-1|start=S-1 again:OK start=S-1|start=S-2:E_INVALIDARG start=S-1|minWidths[L+2]:E_INVALIDARG start=S-1|minWidths[L+1]:OK start=S-1|requestedLength=L",
                        string.Join("|", results));

                    var rects = GetItemRects(repeater, itemCount);
                    VerifyLinesConsistent(linedFlowLayout, rects, scrollViewer.VerticalOffset, 300.0, itemCount);
                    Verify.IsTrue(rects.Values.Any(r => r.Y >= scrollViewer.VerticalOffset && r.Y < scrollViewer.VerticalOffset + 300.0), "Items in the viewport are realized.");
                });
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        private static void ValidateItemsInfoRequestedArgs(LinedFlowLayoutItemsInfoRequestedEventArgs args, int start, int length, List<string> results)
        {
            Func<int, int, double[]> ratios = (first, count) => Enumerable.Repeat(100.0 / c_lineHeight, count).ToArray();
            Func<string> startLabel = () =>
            {
                int delta = args.ItemsRangeStartIndex - start;
                return "start=S" + (delta == 0 ? string.Empty : delta.ToString(global::System.Globalization.CultureInfo.InvariantCulture));
            };
            Action<string, Action> attempt = (label, action) =>
            {
                string outcome;
                try
                {
                    action();
                    outcome = "OK";
                }
                catch (Exception e)
                {
                    outcome = e.HResult == E_INVALIDARG ? "E_INVALIDARG" : $"0x{e.HResult:X8}";
                }
                results.Add($"{label}:{outcome} {startLabel()}");
            };

            results.Add("requestedLength=" + (args.ItemsRangeRequestedLength == length ? "L" : args.ItemsRangeRequestedLength.ToString(global::System.Globalization.CultureInfo.InvariantCulture)));
            attempt("start=-1", () => args.ItemsRangeStartIndex = -1);
            attempt("start=S+1", () => args.ItemsRangeStartIndex = start + 1);
            attempt("start=S", () => args.ItemsRangeStartIndex = start);
            attempt("ratios[L-1]", () => args.SetDesiredAspectRatios(ratios(start, length - 1)));
            attempt("start=S-1", () => args.ItemsRangeStartIndex = start - 1);
            attempt("ratios[L]", () => args.SetDesiredAspectRatios(ratios(start - 1, length)));
            attempt("ratios[L+1]", () => args.SetDesiredAspectRatios(ratios(start - 1, length + 1)));
            attempt("start=S-1 again", () => args.ItemsRangeStartIndex = start - 1);
            attempt("start=S-2", () => args.ItemsRangeStartIndex = start - 2);
            attempt("minWidths[L+2]", () => args.SetMinWidths(new double[length + 2]));
            attempt("minWidths[L+1]", () => args.SetMinWidths(new double[length + 1]));
            results.Add("requestedLength=" + (args.ItemsRangeRequestedLength == length ? "L" : args.ItemsRangeRequestedLength.ToString(global::System.Globalization.CultureInfo.InvariantCulture)));
        }

        // Scenario: 20 items of 100px (aspect ratio 2) in 520px lines with ItemsStretch=Fill on the fast path; first
        //           without a maximum width (reference), then with args.MaxWidth = 102. 520 / 100 = 5.2 items per line
        //           snaps to 1.1^17 = 5.05, so lines hold 5 items that Fill stretches to 104px (scale factor 1.04 > 1).
        //           (A per-item maximum given through SetMaxWidths alone is ignored by the product,
        //           PC-LFL-PER-ITEM-MAXWIDTH-IGNORED, and is not exercised.)
        // Expected: the reference stretches items beyond 102px; with the maximum width each item is arranged
        //           at min(102, its reference width) on the same line as in the reference (LinedFlowLayout::GetArrangeWidth
        //           applies the cap to the stretched width).
        // A failure means: apps that cap item widths through ItemsInfoRequested would get stretched items wider than the cap.
        [TestMethod]
        [TestProperty("Description", "Verifies a maximum width supplied through ItemsInfoRequested (args.MaxWidth) caps the width of items stretched by ItemsStretch=Fill on the fast path.")]
        public void VerifyFastPathMaxWidthLimitsStretchedItems()
        {
            const int itemCount = 20;
            const double maxWidth = 102.0;
            Dictionary<int, Rect> referenceRects = null;

            try
            {
                foreach (string mode in new string[] { "none", "MaxWidth" })
                {
                    ItemsRepeater repeater = null;
                    LinedFlowLayout linedFlowLayout = null;
                    int requests = 0;
                    double observedMaxWidth = -1.0;

                    RunGuarded("Create " + mode, () =>
                    {
                        repeater = CreateRepeater(itemWidths: Enumerable.Repeat(100.0, itemCount), repeaterWidth: 520.0, linedFlowLayout: out linedFlowLayout);
                        linedFlowLayout.ItemsStretch = LinedFlowLayoutItemsStretch.Fill;
                        AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                        {
                            requests++;
                            args.ItemsRangeStartIndex = 0;
                            args.SetDesiredAspectRatios(Enumerable.Repeat(100.0 / c_lineHeight, itemCount).ToArray());
                            if (mode == "MaxWidth")
                            {
                                args.MaxWidth = maxWidth;
                                observedMaxWidth = args.MaxWidth;
                            }
                        });
                    });

                    SettleLayoutGuarded();

                    VerifyNoHandlerFailure("ItemsInfoRequested handler (" + mode + ")");
                    RunGuarded("Verify " + mode, () =>
                    {
                        Verify.IsGreaterThan(requests, 0, "ItemsInfoRequested was raised.");
                        Verify.AreEqual(mode == "MaxWidth" ? maxWidth : -1.0, observedMaxWidth, "args.MaxWidth reads back the value set by the handler.");
                        Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex, "Fast path.");
                        var rects = GetItemRects(repeater, itemCount);
                        Verify.AreEqual(itemCount, rects.Count, "All items are realized.");
                        double widest = rects.Values.Max(r => r.Width);
                        double narrowest = rects.Values.Min(r => r.Width);
                        Log.Comment($"{mode}: widths {narrowest}..{widest}");
                        if (mode == "none")
                        {
                            Verify.IsGreaterThan(widest, maxWidth + 0.5, "Precondition: without a maximum, Fill stretches items beyond 102px.");
                            Verify.IsLessThan(Math.Abs(widest - 104.0), 0.5, "Precondition: five items per 520px line are stretched to 104px.");
                            referenceRects = rects;
                        }
                        else
                        {
                            Verify.IsLessThanOrEqual(widest, maxWidth + 0.5, "No item is wider than the maximum width.");
                            Verify.IsLessThan(Math.Abs(widest - maxWidth), 0.5, "Stretched items are clamped to exactly the maximum width.");
                            for (int i = 0; i < itemCount; i++)
                            {
                                Verify.IsLessThan((double)(Math.Abs(rects[i].Width - Math.Min(maxWidth, referenceRects[i].Width))), 0.5, $"{mode}: item {i} width is min(102, reference width).");
                                Verify.IsLessThan((double)(Math.Abs(rects[i].Y - referenceRects[i].Y)), 0.5, $"{mode}: item {i} stays on its reference line.");
                            }
                        }
                        DetachLayoutsCore();
                    });
                }
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 400 items with varying widths on the fast path (all aspect ratios supplied) in a 300px ScrollViewer;
        //           scroll down and back up in half-viewport steps.
        // Expected: at every step the items in the viewport are realized, every realized item is on a line and, for any
        //           item realized at several steps, at the same position each time; within a line items are ordered by
        //           index from left to right.
        // A failure means: scrolling a LinedFlowLayout with items info would move items between lines or leave gaps.
        [TestMethod]
        [TestProperty("Description", "Verifies that on the LinedFlowLayout fast path, scrolling in small steps keeps every item at a stable position and realizes the viewport.")]
        public void VerifyFastPathSmallScrollStepsKeepLineAssignment()
        {
            const int itemCount = 400;
            Func<int, double> widthOf = (i) => 70.0 + (i % 3) * 30.0;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            var positions = new Dictionary<int, Rect>();

            try
            {
                RunGuarded("Create", () =>
                {
                    repeater = CreateScrollingRepeater(Enumerable.Range(0, itemCount).Select(widthOf), 520.0, 300.0, viewChanged, out linedFlowLayout, out scrollViewer);
                    AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                    {
                        args.ItemsRangeStartIndex = 0;
                        args.SetDesiredAspectRatios(Enumerable.Range(0, itemCount).Select(i => widthOf(i) / c_lineHeight).ToArray());
                    });
                });

                SettleLayoutGuarded();

                foreach (double offset in new double[] { 0, 150, 300, 450, 600, 450, 300, 150, 0 })
                {
                    RunGuarded("Scroll to " + offset, () =>
                    {
                        if (scrollViewer.VerticalOffset != offset)
                        {
                            viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, offset, null, disableAnimation: true));
                        }
                        else
                        {
                            viewChanged.Set();
                        }
                    });
                    Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged.");
                    SettleLayoutGuarded();

                    VerifyNoHandlerFailure("ItemsInfoRequested handler at " + offset);
                    RunGuarded("Verify at " + offset, () =>
                    {
                        Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex, "Fast path.");
                        var rects = GetItemRects(repeater, itemCount);
                        Verify.IsGreaterThan(rects.Count, 0);
                        foreach (var entry in rects)
                        {
                            double line = entry.Value.Y / c_lineHeight;
                            Verify.IsLessThan(Math.Abs(line - Math.Round(line)), 0.02, $"Item {entry.Key} is on a line.");
                            Rect previous;
                            if (positions.TryGetValue(entry.Key, out previous))
                            {
                                Verify.IsLessThan((double)(Math.Abs(previous.X - entry.Value.X) + Math.Abs(previous.Y - entry.Value.Y)), 0.5, $"Item {entry.Key} keeps its position.");
                            }
                            else
                            {
                                positions[entry.Key] = entry.Value;
                            }
                            Rect next;
                            if (rects.TryGetValue(entry.Key + 1, out next) && Math.Abs(next.Y - entry.Value.Y) < 0.5)
                            {
                                Verify.IsGreaterThan((double)next.X, (double)entry.Value.X, $"Item {entry.Key + 1} follows item {entry.Key} on its line.");
                            }
                        }
                        // The items overlapping the middle of the viewport are realized.
                        double middle = offset + 150.0;
                        Verify.IsTrue(rects.Values.Any(r => r.Y <= middle && r.Y + c_lineHeight > middle), "The line in the middle of the viewport is realized.");
                    });
                }
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: a NonVirtualizingLayout forwards to a LinedFlowLayout (non-virtualizing mode, infinite realization
        //           rect) whose ItemsInfoRequested handler supplies every aspect ratio; a virtualizing repeater with the same
        //           items and handler is the reference. Then the collection is cleared and refilled.
        // Expected: the hosted layout requests the info for the whole collection (start 0, length ItemCount) and places
        //           every item exactly like the virtualizing reference; once the collection is empty the repeater has no
        //           height and no realized item; after refilling, the new items are laid out on the first line.
        // A failure means: LinedFlowLayout used inside another layout would request wrong item ranges or mis-place items.
        [TestMethod]
        [TestProperty("Description", "Verifies a LinedFlowLayout hosted by a NonVirtualizingLayout requests items info for the whole collection, lays items out like a virtualizing host, and handles the collection becoming empty.")]
        public void VerifyLinedFlowLayoutHostedByNonVirtualizingLayout()
        {
            const int itemCount = 12;
            Func<int, double> widthOf = (i) => 80.0 + (i % 3) * 20.0;
            ItemsRepeater hostedRepeater = null, referenceRepeater = null;
            LinedFlowLayout hostedLayout = null, referenceLayout = null;
            ObservableCollection<UIElement> hostedItems = null;
            var hostedRequests = new List<Tuple<int, int>>();

            try
            {
                RunGuarded("Create", () =>
                {
                    var panel = new StackPanel() { VerticalAlignment = VerticalAlignment.Top, HorizontalAlignment = HorizontalAlignment.Left };
                    foreach (bool hosted in new bool[] { true, false })
                    {
                        var layout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                        AddGuardedItemsInfoRequested(layout, args =>
                        {
                            if (hosted)
                            {
                                hostedRequests.Add(Tuple.Create(args.ItemsRangeStartIndex, args.ItemsRangeRequestedLength));
                            }
                            int count = ((ItemsRepeater)(hosted ? hostedRepeater : referenceRepeater)).ItemsSourceView.Count;
                            args.ItemsRangeStartIndex = 0;
                            args.SetDesiredAspectRatios(Enumerable.Range(0, count).Select(i => widthOf(i) / c_lineHeight).ToArray());
                        });
                        var items = CreateItems(Enumerable.Range(0, itemCount).Select(widthOf));
                        var repeater = new ItemsRepeater() {
                            Layout = hosted ? (Layout)new LinedFlowLayoutHostingLayout(layout) : layout,
                            ItemsSource = items,
                            Width = 300.0,
                            HorizontalAlignment = HorizontalAlignment.Left,
                            VerticalAlignment = VerticalAlignment.Top
                        };
                        _repeaters.Add(repeater);
                        panel.Children.Add(repeater);
                        if (hosted)
                        {
                            hostedRepeater = repeater;
                            hostedLayout = layout;
                            hostedItems = items;
                        }
                        else
                        {
                            referenceRepeater = repeater;
                            referenceLayout = layout;
                        }
                    }
                    Content = panel;
                });

                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handlers (laid out)");
                RunGuarded("Laid out", () =>
                {
                    Log.Comment("Hosted requests: " + string.Join(" ", hostedRequests.Select(r => $"[{r.Item1},{r.Item2}]")));
                    Verify.IsGreaterThan(hostedRequests.Count, 0, "The hosted layout raised ItemsInfoRequested.");
                    Verify.IsTrue(hostedRequests.All(r => r.Item1 == 0 && r.Item2 == itemCount), "The hosted layout requests the whole collection.");
                    var hostedRects = GetItemRects(hostedRepeater, itemCount);
                    Verify.AreEqual(itemCount, hostedRects.Count, "Every item is realized by the non-virtualizing host.");
                    VerifyRects(GetItemRects(referenceRepeater, itemCount), hostedRects, "Hosted vs virtualizing");
                    Verify.IsGreaterThan((double)hostedRepeater.DesiredSize.Height, (double)c_lineHeight, "Several lines are laid out.");
                    Verify.AreEqual(referenceRepeater.DesiredSize.Height, hostedRepeater.DesiredSize.Height, "Same height as the virtualizing host.");
                    hostedRequests.Clear();

                    hostedItems.Clear();
                });

                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handlers (empty)");
                RunGuarded("Empty", () =>
                {
                    Verify.AreEqual(0.0, hostedRepeater.DesiredSize.Height, "An empty collection has no height.");
                    Verify.IsNull(hostedRepeater.TryGetElement(0), "No item is realized.");
                    Verify.AreEqual(0, hostedRequests.Count, "No items info is requested for an empty collection.");

                    for (int i = 0; i < 3; i++)
                    {
                        hostedItems.Add(CreateItem(widthOf(i)));
                    }
                });

                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handlers (refilled)");
                RunGuarded("Refilled", () =>
                {
                    Verify.IsTrue(hostedRequests.Count > 0 && hostedRequests.All(r => r.Item1 == 0 && r.Item2 == 3), "The new collection is requested as a whole.");
                    var rects = GetItemRects(hostedRepeater, 3);
                    Verify.AreEqual(3, rects.Count);
                    double x = 0.0;
                    for (int i = 0; i < 3; i++)
                    {
                        Verify.AreEqual(0.0, rects[i].Y, $"Item {i} is on the first line.");
                        Verify.IsLessThan((double)(Math.Abs(rects[i].X - x)), 0.5, $"Item {i} X");
                        Verify.IsLessThan((double)(Math.Abs(rects[i].Width - widthOf(i))), 0.5, $"Item {i} width");
                        x += widthOf(i);
                    }
                    Verify.IsLessThan((double)(Math.Abs(hostedRepeater.DesiredSize.Height - c_lineHeight)), 0.5, "One line.");
                });

                // Hosted without items info (regular path): after its items were added the layout keeps requesting
                // asynchronous measure passes (Layout.MeasureInvalidated) to pick up late size changes, and stops once its
                // collection is empty.
                LinedFlowLayout timerLayout = null;
                ObservableCollection<UIElement> timerItems = null;
                var measureRequested = new global::System.Threading.ManualResetEvent(false);
                RunGuarded("Create hosted layout without items info", () =>
                {
                    timerLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    AddMeasureInvalidatedHandler(timerLayout, () => measureRequested.Set());
                    timerItems = CreateItems(Enumerable.Range(0, itemCount).Select(widthOf));
                    var timerRepeater = new ItemsRepeater() {
                        Layout = new LinedFlowLayoutHostingLayout(timerLayout),
                        ItemsSource = timerItems,
                        Width = 300.0,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(timerRepeater);
                    Content = timerRepeater;
                });

                // Requests raised synchronously by the first layout pass are discarded; the asynchronous ones come from a timer
                // that keeps ticking for about 5 seconds after that pass, so they are kept even if they fire while the layout settles.
                SettleLayoutGuarded(afterFirstLayoutPass: () => measureRequested.Reset());
                VerifyNoHandlerFailure("MeasureInvalidated handler (populated)");
                Verify.IsTrue(measureRequested.WaitOne(6000), "Without items info, the hosted layout requests asynchronous measure passes after its items were added.");

                RunGuarded("Empty the hosted layout without items info", () => timerItems.Clear());
                SettleLayoutGuarded();
                measureRequested.Reset();
                Verify.IsFalse(measureRequested.WaitOne(2500), "Once its collection is empty, the hosted layout requests no further asynchronous measure pass.");
                VerifyNoHandlerFailure("MeasureInvalidated handler (emptied)");
            }
            finally
            {
                // Take the repeaters out of the tree before their layouts are detached, so the hosted repeater is not
                // re-laid out with the default layout (see PC-REPEATER-LAYOUT-SWITCH-OWNERSHIP).
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: in a horizontal StackPanel (infinite width), lay out items that have no width of their own but a
        //           MinWidth of 80 (their desired width is their MinWidth) with MinItemSpacing 10.
        // Expected: the MinWidth items are arranged 80px wide on one line, 90px apart, and the repeater is n*80 + (n-1)*10
        //           wide; each item is first measured with an unconstrained width and last measured with its MinWidth (80)
        //           and the line height as available size; after measuring the new items at their MinWidth the layout
        //           requests an asynchronous measure pass (Layout.MeasureInvalidated). (Zero-height items without a LineHeight are not laid out here: that hits a chk assert,
        //           PC-LFL-ZERO-HEIGHT-UIELEMENT-ITEMS.)
        // A failure means: items that rely on MinWidth would be collapsed or overlap in unconstrained containers.
        [TestMethod]
        [TestProperty("Description", "Verifies an unconstrained LinedFlowLayout line sizes items to their MinWidth.")]
        public void VerifyUnconstrainedLineMeasuresMinWidthItems()
        {
            const double minItemSpacing = 10.0;
            const int itemCount = 4;
            var measureRequested = new global::System.Threading.ManualResetEvent(false);

            try
            {
                ItemsRepeater repeater = null;
                LinedFlowLayout linedFlowLayout = null;

                RunGuarded("Create", () =>
                {
                    linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight, MinItemSpacing = minItemSpacing });
                    repeater = new ItemsRepeater() {
                        Layout = linedFlowLayout,
                        ItemsSource = new ObservableCollection<UIElement>(Enumerable.Range(0, itemCount).Select(i => (UIElement)new MeasureRecordingPanel() { MinWidth = 80.0, Height = c_lineHeight })),
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(repeater);
                    AddMeasureInvalidatedHandler(linedFlowLayout, () => measureRequested.Set());
                    var panel = new StackPanel() { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Top };
                    panel.Children.Add(repeater);
                    Content = panel;
                });

                // Items newly measured at their MinWidth make the layout request asynchronous measure passes, in case their
                // content changes their desired width later. Requests raised synchronously by the first layout pass are
                // discarded; the timer-driven ones (about 5 seconds of ticks after that pass) are kept even if they fire while
                // the layout settles.
                SettleLayoutGuarded(afterFirstLayoutPass: () => measureRequested.Reset());

                VerifyNoHandlerFailure("MeasureInvalidated handler");
                Verify.IsTrue(measureRequested.WaitOne(6000), "The layout requests an asynchronous measure pass after measuring new items at their MinWidth.");
                SettleLayoutGuarded();

                RunGuarded("MinWidth items", () =>
                {
                    Log.Comment($"Repeater DesiredSize={repeater.DesiredSize}");
                    Verify.IsLessThan((double)(Math.Abs(repeater.DesiredSize.Width - (itemCount * 80.0 + (itemCount - 1) * minItemSpacing))), 0.5, "Desired width is the MinWidths plus spacing.");
                    Verify.IsLessThan((double)(Math.Abs(repeater.DesiredSize.Height - c_lineHeight)), 0.5, "One line.");
                    for (int i = 0; i < itemCount; i++)
                    {
                        var element = (FrameworkElement)repeater.TryGetElement(i);
                        Verify.IsNotNull(element, $"Item {i} is realized.");
                        var slot = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(element);
                        Verify.IsLessThan((double)(Math.Abs(slot.X - i * (80.0 + minItemSpacing))), 0.5, $"Item {i} X");
                        Verify.IsLessThan((double)(Math.Abs(slot.Width - 80.0)), 0.5, $"Item {i} width is its MinWidth.");
                        Verify.AreEqual(0.0, slot.Y, $"Item {i} Y");
                        Verify.IsLessThan(Math.Abs(element.ActualWidth - 80.0), 0.5, $"Item {i} renders at its MinWidth.");
                        var sizes = ((MeasureRecordingPanel)element).AvailableSizes;
                        Log.Comment($"Item {i} measured with: {string.Join(" ", sizes.Select(size => size.ToString()))}");
                        Verify.IsTrue(sizes.Any(size => double.IsPositiveInfinity(size.Width)), $"Item {i} was measured with an unconstrained width.");
                        Verify.AreEqual(80.0, sizes.Last().Width, $"Item {i} was last measured with its MinWidth as available width.");
                        Verify.AreEqual(c_lineHeight, sizes.Last().Height, $"Item {i} was last measured with the line height.");
                    }
                });
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: with LinedFlowLayout debug output and logging on, change ItemsJustification and ItemsStretch, set them
        //           to their current value again, then turn the output off and change ItemsJustification again.
        // Expected: in DBG builds each value change is reported once with the property name ("property:
        //           ItemsJustification" / "property: ItemsStretch"), setting the same value again keeps it, and nothing is
        //           reported once the output and logging are off; the property values are always applied. Whether a same-value
        //           set is traced is not asserted (the property-changed callback may run for re-boxed enum values).
        // A failure means: LinedFlowLayout property-change diagnostics used to investigate layout issues would name the
        //                  wrong property or keep logging after being turned off.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayout reports ItemsJustification/ItemsStretch changes by name in its DBG debug output only while that output is on.")]
        public void VerifyItemsJustificationChangeIsTracedWithDebugOutput()
        {
            var messages = new List<string>();
            ObjectMUXControlsTestHooksLoggingMessageHandler onLoggingMessage = (sender, args) =>
            {
                if (args.Message.Contains("(property: "))
                {
                    messages.Add(args.Message);
                }
            };

            try
            {
                RunGuarded("Trace", () =>
                {
                    bool isDebugBuild = IsDebugBuild();
                    var linedFlowLayout = new LinedFlowLayout();
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.LoggingMessage += onLoggingMessage;

                    int justificationCount = -1, stretchCount = -1, countBeforeSameValues = -1, messagesWhileOff = -1;
                    try
                    {
                        linedFlowLayout.ItemsJustification = LinedFlowLayoutItemsJustification.Center;
                        Verify.AreEqual(LinedFlowLayoutItemsJustification.Center, linedFlowLayout.ItemsJustification);
                        justificationCount = messages.Count(m => m.Contains("(property: ItemsJustification)"));

                        linedFlowLayout.ItemsStretch = LinedFlowLayoutItemsStretch.Fill;
                        Verify.AreEqual(LinedFlowLayoutItemsStretch.Fill, linedFlowLayout.ItemsStretch);
                        stretchCount = messages.Count(m => m.Contains("(property: ItemsStretch)"));

                        countBeforeSameValues = messages.Count;
                        linedFlowLayout.ItemsJustification = LinedFlowLayoutItemsJustification.Center;
                        linedFlowLayout.ItemsStretch = LinedFlowLayoutItemsStretch.Fill;
                        Verify.AreEqual(LinedFlowLayoutItemsJustification.Center, linedFlowLayout.ItemsJustification, "Setting the same value keeps it.");
                        Verify.AreEqual(LinedFlowLayoutItemsStretch.Fill, linedFlowLayout.ItemsStretch, "Setting the same value keeps it.");

                        // Turn off both the debug output and the type logging level: the LoggingMessage hook is then not raised
                        // even if an ETW session enables the provider.
                        MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                        MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                        int countBeforeOff = messages.Count;
                        linedFlowLayout.ItemsJustification = LinedFlowLayoutItemsJustification.End;
                        Verify.AreEqual(LinedFlowLayoutItemsJustification.End, linedFlowLayout.ItemsJustification);
                        messagesWhileOff = messages.Count - countBeforeOff;
                    }
                    finally
                    {
                        // Restored in this callback even if a check above fails.
                        MUXControlsTestHooks.LoggingMessage -= onLoggingMessage;
                        MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                        MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    }

                    Log.Comment($"DBG build: {isDebugBuild}; messages: {string.Join(" | ", messages)}");
                    Verify.AreEqual(isDebugBuild ? 1 : 0, justificationCount, "ItemsJustification change reported by name.");
                    Verify.AreEqual(isDebugBuild ? 1 : 0, stretchCount, "ItemsStretch change reported by name.");
                    Verify.AreEqual(isDebugBuild ? 2 : 0, countBeforeSameValues, "Only the two changes were reported.");
                    Verify.AreEqual(0, messagesWhileOff, "Nothing is reported once the debug output and logging are off.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    MUXControlsTestHooks.LoggingMessage -= onLoggingMessage;
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                });
            }
        }

        // Scenario: 400 items of 100px in a 300px ScrollViewer are laid out on the regular path without items info; then an
        //           ItemsInfoRequested handler is attached that reports an aspect ratio of 3 (150px) for the requested items
        //           only, and InvalidateItemsInfo is called; finally the view is scrolled far away.
        // Expected: the handler is asked for a range that does not cover the whole collection (regular path); on the
        //           frozen lines inside the supplied range the supplied ratio overrides the measured 100px: lines hold at most
        //           4 items (5 at 100px), items on a line have equal widths of at most 150px and a line is at most 520px wide;
        //           after scrolling far, a new range after the first one is requested and its lines have the same makeup. In
        //           DBG builds the log item index 2 (inside the first supplied range) is kept and a trace from
        //           SetDesiredAspectRatioFromItemsInfo names it; when the items info is supplied again with a log item index
        //           that no item has, no item-gated diagnostics are reported (the traces are gated by the item index).
        // A failure means: sizing info that arrives after items were measured (e.g. image dimensions loaded later) would be
        //                  ignored.
        [TestMethod]
        [TestProperty("Description", "Verifies aspect ratios supplied through ItemsInfoRequested for the requested range override previously measured item widths on the regular path, also for a new range after scrolling.")]
        public void VerifyLateItemsInfoOverridesMeasuredAspectRatios()
        {
            const int itemCount = 400;
            const double suppliedWidth = 150.0;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            var requests = new List<Tuple<int, int>>();
            LogItemIndexCapture logCapture = null;
            bool isDebugBuild = false;
            const int controlLogItemIndex = itemCount + 100;
            int requestsBeforeControl = -1;

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    repeater = CreateScrollingRepeater(Enumerable.Repeat(100.0, itemCount), 520.0, 300.0, viewChanged, out linedFlowLayout, out scrollViewer);
                });

                SettleLayoutGuarded();

                RunGuarded("Attach", () =>
                {
                    Verify.AreEqual(-1, linedFlowLayout.RequestedRangeStartIndex, "No items info yet.");
                    AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                    {
                        requests.Add(Tuple.Create(args.ItemsRangeStartIndex, args.ItemsRangeRequestedLength));
                        args.SetDesiredAspectRatios(Enumerable.Repeat(suppliedWidth / c_lineHeight, args.ItemsRangeRequestedLength).ToArray());
                    });
                    // Item 2 is in the first requested range: its items-info diagnostics are reported while its supplied width is applied.
                    logCapture = new LogItemIndexCapture();
                    LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, 2);
                    linedFlowLayout.InvalidateItemsInfo();
                });

                SettleLayoutGuarded();

                int firstRangeEnd = -1;
                VerifyNoHandlerFailure("ItemsInfoRequested handler (supplied)");
                RunGuarded("Supplied", () =>
                {
                    Log.Comment("Requests: " + string.Join(" ", requests.Select(r => $"[{r.Item1},{r.Item2}]")));
                    Verify.IsGreaterThan(requests.Count, 0, "ItemsInfoRequested was raised.");
                    var last = requests.Last();
                    Verify.IsLessThan(last.Item2, itemCount, "Only a part of the collection is requested.");
                    Verify.AreEqual(last.Item1, linedFlowLayout.RequestedRangeStartIndex, "RequestedRangeStartIndex is the supplied range start.");
                    Verify.AreEqual(last.Item2, linedFlowLayout.RequestedRangeLength, "RequestedRangeLength is the supplied range length.");
                    firstRangeEnd = last.Item1 + last.Item2 - 1;
                    Verify.IsTrue(last.Item1 <= 2 && 2 <= firstRangeEnd, $"Item 2 is in the supplied range [{last.Item1}, {firstRangeEnd}].");
                    VerifySuppliedLineMakeup(repeater, linedFlowLayout, last.Item1, firstRangeEnd, suppliedWidth, 520.0);
                    logCapture.Check(2, isDebugBuild, linedFlowLayout, "SetDesiredAspectRatioFromItemsInfo");

                    // Control: the same items info again with a log item index that no item has.
                    logCapture.Stop();
                    logCapture = new LogItemIndexCapture();
                    LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, controlLogItemIndex);
                    requestsBeforeControl = requests.Count;
                    linedFlowLayout.InvalidateItemsInfo();
                });

                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (control)");
                RunGuarded("Control", () =>
                {
                    Verify.IsGreaterThan(requests.Count, requestsBeforeControl, "The items info was requested again.");
                    logCapture.CheckNoGatedTraces(controlLogItemIndex, "SetDesiredAspectRatioFromItemsInfo");
                    requests.Clear();
                    viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, 4500, null, disableAnimation: true));
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling.");
                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (far)");
                RunGuarded("Far", () =>
                {
                    Log.Comment("Requests after scrolling: " + string.Join(" ", requests.Select(r => $"[{r.Item1},{r.Item2}]")));
                    Verify.IsTrue(requests.Any(r => r.Item1 > firstRangeEnd), "A range after the first one is requested.");
                    var last = requests.Last();
                    VerifySuppliedLineMakeup(repeater, linedFlowLayout, last.Item1, last.Item1 + last.Item2 - 1, suppliedWidth, 520.0);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    logCapture?.Stop();
                    if (linedFlowLayout != null)
                    {
                        LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, -1);
                    }
                });
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Checks the lines made of realized items of [first, last] that are inside the frozen range (the lines the layout
        // keeps stable around the viewport): items supplied with a wider aspect ratio than measured make shorter lines.
        private static void VerifySuppliedLineMakeup(ItemsRepeater repeater, LinedFlowLayout linedFlowLayout, int first, int last, double suppliedWidth, double lineWidth)
        {
            int firstFrozen = LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(linedFlowLayout);
            int lastFrozen = LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(linedFlowLayout);
            var rects = new Dictionary<int, Rect>();
            for (int i = first; i <= last; i++)
            {
                var element = repeater.TryGetElement(i) as FrameworkElement;
                if (element != null)
                {
                    var slot = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(element);
                    if (i >= firstFrozen && i <= lastFrozen)
                    {
                        rects[i] = slot;
                    }
                    else
                    {
                        Log.Comment($"Item {i} outside the frozen range {firstFrozen}..{lastFrozen}: {FormatRect(slot)}");
                    }
                }
            }
            Log.Comment($"{rects.Count} realized frozen items in [{first}, {last}] (frozen {firstFrozen}..{lastFrozen}).");
            Verify.IsGreaterThan(rects.Count, 0, "Some frozen items of the supplied range are realized.");

            // Only whole lines: skip the partial lines at both ends of the checked range.
            var lines = rects.GroupBy(r => Math.Round(r.Value.Y / c_lineHeight)).OrderBy(g => g.Key).ToList();
            int checkedLines = 0;
            foreach (var line in lines)
            {
                if (line == lines.First() || line == lines.Last())
                {
                    continue;
                }
                var indexes = line.Select(r => r.Key).OrderBy(i => i).ToList();
                checkedLines++;
                var widths = indexes.Select(i => (double)rects[i].Width).ToList();
                string description = string.Join(" ", indexes.Select(i => i + ":" + FormatRect(rects[i])));
                Verify.IsLessThanOrEqual(indexes.Count, 4, $"Line {line.Key} holds at most 4 items of the supplied ratio: {description}");
                Verify.IsLessThan(widths.Max() - widths.Min(), 0.5, $"Line {line.Key}: equal widths for equal ratios: {description}");
                Verify.IsLessThanOrEqual(widths.Max(), suppliedWidth + 0.5, $"Line {line.Key}: no item is wider than its supplied width: {description}");
                Verify.IsLessThanOrEqual(widths.Sum(), lineWidth + 0.5, $"Line {line.Key} fits in {lineWidth}px: {description}");
                Verify.IsGreaterThan(widths.Min(), lineWidth / 5.0 + 0.5, $"Line {line.Key}: items are wider than five per line would allow: {description}");
            }
            Verify.IsGreaterThan(checkedLines, 0, "At least one whole line was checked.");
        }

        // Scenario: 400 items of a DataTemplate in a 300px ScrollViewer (LinedFlowLayout), scrolled to 5000px; insert three
        //           items at index 0.
        // Expected: right after the insertion (before any layout pass), every realized element reports its item's new index
        //           (old index + 3) and the layout's first/last realized item indexes (LayoutsTestHooks) moved by +3; after the
        //           next layout pass every realized element shows the item at its index.
        // A failure means: inserting before the realized items would make elements show the wrong items.
        [TestMethod]
        [TestProperty("Description", "Verifies inserting items before the realized range of a scrolled LinedFlowLayout shifts the realized elements' indexes and keeps the element/item mapping.")]
        public void VerifyInsertBeforeRealizedRangeShiftsLinedFlowLayoutItems()
        {
            const int itemCount = 400;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            ObservableCollection<string> data = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);

            try
            {
                RunGuarded("Create", () =>
                {
                    data = new ObservableCollection<string>(Enumerable.Range(0, itemCount).Select(i => "Item #" + i));
                    linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    repeater = new ItemsRepeater() {
                        Layout = linedFlowLayout,
                        ItemsSource = data,
                        ItemTemplate = (DataTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                            @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                                  <Border Width='100' Height='50'><TextBlock Text='{Binding}'/></Border>
                              </DataTemplate>"),
                        Width = 520.0
                    };
                    _repeaters.Add(repeater);
                    scrollViewer = new ScrollViewer() { Content = repeater, Height = 300, Width = 540 };
                    scrollViewer.ViewChanged += (sender, args) =>
                    {
                        if (!args.IsIntermediate)
                        {
                            viewChanged.Set();
                        }
                    };
                    Content = scrollViewer;
                });

                SettleLayoutGuarded();
                RunGuarded("Scroll", () => { viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, 5000, null, disableAnimation: true)); });
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling.");
                SettleLayoutGuarded();

                RunGuarded("Insert", () =>
                {
                    var before = new Dictionary<UIElement, int>();
                    for (int i = 0; i < itemCount; i++)
                    {
                        var element = repeater.TryGetElement(i);
                        if (element != null)
                        {
                            before[element] = i;
                        }
                    }
                    Log.Comment($"{before.Count} realized elements from {before.Values.Min()} to {before.Values.Max()}.");
                    Verify.IsGreaterThan(before.Values.Min(), 3, "The realized range starts after the inserted items.");
                    int firstRealizedBefore = LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout);
                    int lastRealizedBefore = LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout);
                    Verify.IsGreaterThan(firstRealizedBefore, 3, "The layout's realized range starts after the inserted items.");

                    data.Insert(0, "New #2");
                    data.Insert(0, "New #1");
                    data.Insert(0, "New #0");

                    // No layout pass has run yet: the layout's realized range follows the three insertions before it.
                    Verify.AreEqual(firstRealizedBefore + 3, LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout), "The first realized item index moved by the 3 inserted items.");
                    Verify.AreEqual(lastRealizedBefore + 3, LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout), "The last realized item index moved by the 3 inserted items.");

                    foreach (var entry in before)
                    {
                        Verify.AreEqual(entry.Value + 3, repeater.GetElementIndex(entry.Key), $"The element of old item {entry.Value} represents index {entry.Value + 3}.");
                    }
                });

                SettleLayoutGuarded();

                RunGuarded("Mapping", () =>
                {
                    int realized = 0;
                    for (int i = 0; i < itemCount + 3; i++)
                    {
                        var element = repeater.TryGetElement(i) as Border;
                        if (element != null)
                        {
                            realized++;
                            Verify.AreEqual(data[i], ((TextBlock)element.Child).Text, $"Element at index {i} shows its item.");
                            Verify.AreEqual(i, repeater.GetElementIndex(element));
                        }
                    }
                    Verify.IsGreaterThan(realized, 0, "Items are realized.");
                });
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 600 items of 100px on the regular path in a 275px ScrollViewer with items 12 and 14 locked; scroll to
        //           fractional line offsets and in small steps down and back up. (Shrinking the collection while scrolled
        //           far down is not exercised: it hits a chk assert, PC-LFL-SHRINK-WHILE-SCROLLED.)
        // Expected: at every step the view is at the requested offset or shifted by whole lines (scroll anchoring), the
        //           realized items are aligned on lines, ordered by index, the actual viewport is covered, and
        //           the locked items stay on their locked lines, and scrolling never unlocks them.
        // A failure means: scrolling by fractions of a line or in small steps would mis-place or lose items, or unlock
        //                  locked items.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayout regular-path consistency for fractional and small scroll steps with locked items.")]
        public void VerifyRegularPathFractionalScrollKeepsConsistentLines()
        {
            const int itemCount = 600;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            int line12 = -1, line14 = -1;
            int itemsUnlockedCount = 0;

            try
            {
                RunGuarded("Create", () =>
                {
                    repeater = CreateScrollingRepeater(Enumerable.Repeat(100.0, itemCount), 520.0, 275.0, viewChanged, out linedFlowLayout, out scrollViewer);
                    AddItemsUnlockedHandler(linedFlowLayout, () => itemsUnlockedCount++);
                });

                SettleLayoutGuarded();

                RunGuarded("Lock", () =>
                {
                    line12 = linedFlowLayout.LockItemToLine(12);
                    line14 = linedFlowLayout.LockItemToLine(14);
                    Verify.IsGreaterThan(line12, 0);
                    Verify.IsGreaterThanOrEqual(line14, line12);
                });

                foreach (double offset in new double[] { 25, 75, 1025, 1060, 1100, 775, 400, 130, 60, 0 })
                {
                    RunGuarded("Scroll to " + offset, () =>
                    {
                        viewChanged.Reset();
                        // Scroll anchoring may already have moved the view to this offset; ChangeView then raises no ViewChanged.
                        if (scrollViewer.VerticalOffset != offset)
                        {
                            Verify.IsTrue(scrollViewer.ChangeView(null, offset, null, disableAnimation: true));
                        }
                        else
                        {
                            viewChanged.Set();
                        }
                    });
                    Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged.");
                    SettleLayoutGuarded();

                    RunGuarded("Verify at " + offset, () =>
                    {
                        // Scroll anchoring may move the view by whole lines when lines above the viewport are re-laid out.
                        double actualOffset = scrollViewer.VerticalOffset;
                        double shiftInLines = (actualOffset - offset) / c_lineHeight;
                        Log.Comment($"Requested {offset}, actual {actualOffset}");
                        Verify.IsLessThan(Math.Abs(shiftInLines - Math.Round(shiftInLines)) * c_lineHeight, 0.5, "The view is at the requested offset or shifted by whole lines.");
                        Verify.IsLessThanOrEqual(Math.Abs(actualOffset - offset), c_lineHeight + 0.5, "The view stays within one line of the requested offset.");
                        var rects = GetItemRects(repeater, itemCount);
                        VerifyLinesConsistent(linedFlowLayout, rects, actualOffset, 275.0, itemCount);
                        foreach (var locked in new[] { Tuple.Create(12, line12), Tuple.Create(14, line14) })
                        {
                            Rect rect;
                            if (rects.TryGetValue(locked.Item1, out rect))
                            {
                                Verify.IsLessThan((double)(Math.Abs(rect.Y - locked.Item2 * c_lineHeight)), 1.0, $"Locked item {locked.Item1} stays on line {locked.Item2}.");
                            }
                        }
                    });
                }

                RunGuarded("Unlock state", () => Verify.AreEqual(0, itemsUnlockedCount, "Scrolling does not unlock items."));
            }
            finally
            {
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 60 items of 100px on the regular path in a 300px ScrollViewer; lock items 6 and 8 (and with them item
        //           7) with the log item index on item 7; then make the repeater slightly narrower (the snapped average items
        //           per line does not change) and later widen item 20 from 100px to 130px.
        // Expected: nothing is unlocked, items 6..8 stay on their locked line through both changes, and all items remain
        //           aligned on lines in index order; in DBG builds ComputeItemsLayoutWithLockedItems reports the configured log
        //           item 7; after restoring the 520px width with a log item index that no item has, the items stay on the locked
        //           line and no item-gated diagnostics are reported.
        // A failure means: locked items would jump lines when the available width or another item's width changes.
        [TestMethod]
        [TestProperty("Description", "Verifies items locked on a line keep that line through a small width change of the layout and a width change of another item on the regular path.")]
        public void VerifyLockedItemsKeepLinesAcrossResizeWithFrozenLines()
        {
            const int itemCount = 60;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            ObservableCollection<UIElement> items = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            int lockedLine = -1;
            int itemsUnlockedCount = 0;
            LogItemIndexCapture logCapture = null;
            bool isDebugBuild = false;
            const int controlLogItemIndex = itemCount + 100;

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    repeater = CreateScrollingRepeater(Enumerable.Repeat(100.0, itemCount), 520.0, 300.0, viewChanged, out linedFlowLayout, out scrollViewer);
                    items = (ObservableCollection<UIElement>)repeater.ItemsSource;
                    AddItemsUnlockedHandler(linedFlowLayout, () => itemsUnlockedCount++);
                    // The locked item 7 is logged: its diagnostics are reported while it keeps its locked line.
                    logCapture = new LogItemIndexCapture();
                    LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, 7);
                });

                SettleLayoutGuarded();

                RunGuarded("Lock", () =>
                {
                    lockedLine = linedFlowLayout.LockItemToLine(6);
                    Verify.AreEqual(lockedLine, linedFlowLayout.LockItemToLine(8), "Items 6 and 8 share a line.");
                    Verify.AreEqual(lockedLine, linedFlowLayout.LockItemToLine(7), "Item 7 between them is on that line too.");
                    Verify.AreEqual(GetLineOfItems(repeater, 9, c_lineHeight)[6], lockedLine, "Locked on the line item 6 is displayed on.");
                    repeater.Width = 515.0;
                });

                SettleLayoutGuarded();
                RunGuarded("Narrower", () => VerifyLockedLine(repeater, linedFlowLayout, lockedLine, itemsUnlockedCount, "After the width change"));

                RunGuarded("Item width", () => ((FrameworkElement)items[20]).Width = 130.0);
                SettleLayoutGuarded();
                RunGuarded("Item widened", () =>
                {
                    VerifyLockedLine(repeater, linedFlowLayout, lockedLine, itemsUnlockedCount, "After widening item 20");
                    var element = repeater.TryGetElement(20) as FrameworkElement;
                    Verify.IsNotNull(element);
                    Verify.IsGreaterThanOrEqual((double)(Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(element).Width), (double)(130.0 - 0.5), "Item 20 is arranged at least at its new width.");
                    logCapture.Check(7, isDebugBuild, linedFlowLayout, "ComputeItemsLayoutWithLockedItems");

                    // Control: lay the locked items out again with a log item index that no item has.
                    logCapture.Stop();
                    logCapture = new LogItemIndexCapture();
                    LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, controlLogItemIndex);
                    repeater.Width = 520.0;
                });

                SettleLayoutGuarded();
                RunGuarded("Control", () =>
                {
                    // The control pass laid the locked items out again: the repeater (whose MeasureOverride always measures its
                    // layout) was re-measured and arranged at the restored 520px width.
                    Verify.IsLessThan(Math.Abs(repeater.ActualWidth - 520.0), 0.5, "The repeater was laid out again at the restored 520px width.");
                    VerifyLockedLine(repeater, linedFlowLayout, lockedLine, itemsUnlockedCount, "After restoring the width");
                    logCapture.CheckNoGatedTraces(controlLogItemIndex, "ComputeItemsLayoutWithLockedItems");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    logCapture?.Stop();
                    if (linedFlowLayout != null)
                    {
                        LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, -1);
                    }
                });
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 600 WidthTrackingPanel items (natural width 100px when measured with an unconstrained width, and 4px
        //           narrower than any finite width they are measured with, like wrapped text) on the regular path with
        //           ItemsStretch.Fill in a 500px ScrollViewer scrolled to 2500; (0) a measure pass without relayout; then the
        //           natural width grows by 40px for (1) the first item after the frozen lines, (2) the items just before and
        //           just after the frozen lines, (3) those two items and a frozen item.
        // Expected: (0) every realized item is arranged at the width it now desires and stays on its line; (1) and (2) the
        //           frozen items keep their exact rects while every changed item gets a wider slot, and the
        //           LinedFlowLayoutInvalidated test hook reports ItemDesiredWidthChange; (3) the changed frozen item gets a
        //           wider slot and the realized items stay on lines, in index order, around the viewport. In DBG builds
        //           ArrangeConstrainedLines reports the items whose desired width differs from their recorded width in (0),
        //           and ItemRangesHaveNewDesiredWidths reports <false, false, true>, <true, false, true> and
        //           <true, true, true> in (1), (2) and (3).
        // A failure means: items whose desired width depends on the width they get (text) could overlap or leave gaps, and
        //                  a width change next to the viewport could move the lines the user is looking at.
        [TestMethod]
        [TestProperty("Description", "Verifies regular-path LinedFlowLayout keeps the frozen lines in place when realized items before and/or after them change their desired width, and re-lays them out when a frozen item changes, with items whose desired width depends on their available width.")]
        public void VerifyRegularPathRealizedItemWidthChangesAroundFrozenLines()
        {
            const int itemCount = 600;
            const double viewportHeight = 500.0;
            const double scrollOffset = 2500.0;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            ObservableCollection<UIElement> items = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            var invalidations = new List<global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger>();
            ObjectLayoutsTestHooksLinedFlowLayoutInvalidatedHandler onInvalidated = (sender, args) =>
            {
                if (sender == (object)linedFlowLayout)
                {
                    invalidations.Add(args.InvalidationTrigger);
                }
            };
            MethodTraceCapture capture = null;
            bool isDebugBuild = false;
            Dictionary<int, Rect> baseline = null;
            int firstFrozen = -1, lastFrozen = -1;
            var changedItems = new List<int>();

            Action<string> readFrozenRange = (context) =>
            {
                firstFrozen = LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(linedFlowLayout);
                lastFrozen = LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(linedFlowLayout);
                int firstRealized = LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout);
                int lastRealized = LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout);
                Log.Comment($"{context}: realized {firstRealized}..{lastRealized}, frozen {firstFrozen}..{lastFrozen}, offset {scrollViewer.VerticalOffset}");
                Verify.IsGreaterThanOrEqual(firstFrozen, 0, context + ": precondition, lines are frozen around the viewport.");
                Verify.IsLessThan(firstRealized, firstFrozen, context + ": precondition, items before the frozen lines are realized.");
                Verify.IsLessThan(lastFrozen, lastRealized, context + ": precondition, items after the frozen lines are realized.");
                Verify.IsLessThan(lastRealized, itemCount, context + ": realized indexes are in range.");
            };
            Action<int> grow = (index) =>
            {
                var panel = (WidthTrackingPanel)items[index];
                panel.NaturalWidth += 40.0;
                changedItems.Add(index);
            };
            Action<Dictionary<int, Rect>, string> verifyFrozenAndChanged = (rects, context) =>
            {
                for (int i = firstFrozen; i <= lastFrozen; i++)
                {
                    if (changedItems.Contains(i))
                    {
                        continue;
                    }
                    Rect rect;
                    Verify.IsTrue(rects.TryGetValue(i, out rect), $"{context}: frozen item {i} is realized.");
                    Verify.IsLessThan(
                        (double)(Math.Abs(rect.X - baseline[i].X) + Math.Abs(rect.Y - baseline[i].Y) + Math.Abs(rect.Width - baseline[i].Width) + Math.Abs(rect.Height - baseline[i].Height)),
                        0.5,
                        $"{context}: frozen item {i} keeps its rect {FormatRect(baseline[i])}, actual {FormatRect(rect)}.");
                }
                foreach (int index in changedItems)
                {
                    Rect rect;
                    Verify.IsTrue(rects.TryGetValue(index, out rect), $"{context}: changed item {index} is realized.");
                    Log.Comment($"{context}: changed item {index}: {FormatRect(baseline[index])} -> {FormatRect(rect)}");
                    Verify.IsGreaterThan((double)rect.Width, (double)(baseline[index].Width + 0.5), $"{context}: changed item {index} gets a wider slot.");
                }
            };

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    items = new ObservableCollection<UIElement>(Enumerable.Range(0, itemCount).Select(i => (UIElement)new WidthTrackingPanel() { NaturalWidth = 100.0, Height = c_lineHeight }));
                    linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight, ItemsStretch = LinedFlowLayoutItemsStretch.Fill, MinItemSpacing = 0.0 });
                    repeater = CreateScrollingRepeaterWithItems(items, linedFlowLayout, 520.0, viewportHeight, viewChanged, out scrollViewer);
                    LayoutsTestHooks.LinedFlowLayoutInvalidated += onInvalidated;
                });

                SettleLayoutGuarded();

                RunGuarded("Scroll", () => { viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, scrollOffset, null, disableAnimation: true)); });
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling.");
                SettleLayoutGuarded();

                // (0) A measure pass without relayout re-measures the stretched items with their recorded widths.
                Dictionary<int, Rect> beforePass = null;
                RunGuarded("Pass without relayout", () =>
                {
                    beforePass = GetItemRects(repeater, itemCount);
                    Verify.IsGreaterThan(beforePass.Count, 0, "Items are realized after scrolling.");
                    capture = new MethodTraceCapture("ArrangeConstrainedLines");
                    repeater.InvalidateMeasure();
                });

                SettleLayoutGuarded();

                RunGuarded("After the pass without relayout", () =>
                {
                    try
                    {
                        Log.Comment($"ArrangeConstrainedLines sizedItemIndex traces: {capture.Count("(sizedItemIndex, ")} (DBG build: {isDebugBuild})");
                        if (isDebugBuild)
                        {
                            Verify.IsGreaterThan(capture.Count("(sizedItemIndex, "), 0, "ArrangeConstrainedLines reports items whose desired width differs from their recorded width.");
                        }
                        else
                        {
                            Verify.AreEqual(0, capture.Total, "No ArrangeConstrainedLines diagnostics outside DBG builds.");
                        }
                    }
                    finally
                    {
                        capture.Stop();
                    }

                    var rects = GetItemRects(repeater, itemCount);
                    int checkedItems = 0;
                    foreach (var entry in rects)
                    {
                        var element = (FrameworkElement)repeater.TryGetElement(entry.Key);
                        if (entry.Value.Width == 0.0 && entry.Value.Height == 0.0)
                        {
                            continue;
                        }
                        checkedItems++;
                        Verify.IsLessThan((double)(Math.Abs(entry.Value.Width - element.DesiredSize.Width)), 0.5, $"Item {entry.Key} {FormatRect(entry.Value)} is arranged at its desired width {element.DesiredSize.Width}.");
                        Rect previous;
                        if (beforePass.TryGetValue(entry.Key, out previous) && previous.Height > 0.0)
                        {
                            Verify.IsLessThan((double)(Math.Abs(entry.Value.Y - previous.Y)), 0.5, $"Item {entry.Key} stays on its line ({FormatRect(previous)} -> {FormatRect(entry.Value)}).");
                        }
                    }
                    Verify.IsGreaterThan(checkedItems, 0, "Arranged items were checked.");
                    VerifyLinesConsistent(linedFlowLayout, rects, scrollViewer.VerticalOffset, viewportHeight, itemCount);

                    // (1) Widen the first item after the frozen lines.
                    baseline = rects;
                    readFrozenRange("Before (1)");
                    invalidations.Clear();
                    capture = new MethodTraceCapture("ItemRangesHaveNewDesiredWidths");
                    grow(lastFrozen + 1);
                    repeater.InvalidateMeasure();
                });

                SettleLayoutGuarded();

                RunGuarded("After (1)", () =>
                {
                    var rects = GetItemRects(repeater, itemCount);
                    verifyFrozenAndChanged(rects, "(1) item after the frozen lines");
                    Verify.IsTrue(invalidations.Contains(global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger.ItemDesiredWidthChange), "The desired width change is reported through LinedFlowLayoutInvalidated.");
                    Verify.AreEqual(isDebugBuild, capture.Count("returns <false, false, true>") > 0, "(1) ItemRangesHaveNewDesiredWidths reports a change after the frozen items only (DBG builds).");
                    capture.Clear();

                    // (2) Widen the items just before and just after the frozen lines.
                    baseline = rects;
                    changedItems.Clear();
                    readFrozenRange("Before (2)");
                    invalidations.Clear();
                    grow(firstFrozen - 1);
                    grow(lastFrozen + 1);
                    repeater.InvalidateMeasure();
                });

                SettleLayoutGuarded();

                RunGuarded("After (2)", () =>
                {
                    var rects = GetItemRects(repeater, itemCount);
                    verifyFrozenAndChanged(rects, "(2) items around the frozen lines");
                    Verify.IsTrue(invalidations.Contains(global::Microsoft.UI.Private.Controls.LinedFlowLayoutInvalidationTrigger.ItemDesiredWidthChange), "The desired width changes are reported through LinedFlowLayoutInvalidated.");
                    Verify.AreEqual(isDebugBuild, capture.Count("returns <true, false, true>") > 0, "(2) ItemRangesHaveNewDesiredWidths reports changes before and after the frozen items (DBG builds).");
                    capture.Clear();

                    // (3) Widen the items around the frozen lines and a frozen item.
                    baseline = rects;
                    changedItems.Clear();
                    readFrozenRange("Before (3)");
                    grow(firstFrozen - 1);
                    grow((firstFrozen + lastFrozen) / 2);
                    grow(lastFrozen + 1);
                    repeater.InvalidateMeasure();
                });

                SettleLayoutGuarded();

                RunGuarded("After (3)", () =>
                {
                    try
                    {
                        Verify.AreEqual(isDebugBuild, capture.Count("returns <true, true, true>") > 0, "(3) ItemRangesHaveNewDesiredWidths reports changes before, in and after the frozen items (DBG builds).");
                    }
                    finally
                    {
                        capture.Stop();
                    }
                    var rects = GetItemRects(repeater, itemCount);
                    int frozenItem = changedItems[1];
                    Rect rect;
                    Verify.IsTrue(rects.TryGetValue(frozenItem, out rect), $"Changed frozen item {frozenItem} is realized.");
                    Log.Comment($"(3) changed frozen item {frozenItem}: {FormatRect(baseline[frozenItem])} -> {FormatRect(rect)}");
                    Verify.IsGreaterThan((double)rect.Width, (double)(baseline[frozenItem].Width + 0.5), $"Changed frozen item {frozenItem} gets a wider slot.");
                    VerifyLinesConsistent(linedFlowLayout, rects, scrollViewer.VerticalOffset, viewportHeight, itemCount);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    capture?.Stop();
                    LayoutsTestHooks.LinedFlowLayoutInvalidated -= onInvalidated;
                    Content = null;
                });
                IdleSynchronizer.Wait();
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 400 Border items without a Width (their desired width is their 80px MinWidth, so their measured aspect
        //           ratios start with a low weight) in a 300px ScrollViewer; right after the first layout pass an
        //           ItemsInfoRequested handler is attached that supplies an aspect ratio of 3 (150px) for the requested range
        //           and InvalidateItemsInfo is called; then the view is scrolled far down, where the handler sets the log item
        //           index to the last item of the first new range (an item never measured); finally the handler supplies the
        //           whole collection and the view is scrolled back to the top without invalidating the items info.
        // Expected: the supplied ratio overrides the measured one on the frozen lines at the top and far down (lines of at
        //           most 4 items of equal width, at most 150px each, fitting in 520px); in DBG builds
        //           UpdateAspectRatiosWithItemsInfo reports the logged, never measured item; after scrolling back, the request
        //           for the new sized range is answered with the whole collection and the layout switches to the fast path
        //           (RequestedRangeStartIndex 0, RequestedRangeLength 400, item 0 at (0,0), first line of equal widths of at
        //           most 150px), reported by MeasureOverride in DBG builds.
        // A failure means: aspect ratios supplied by the app for items that are still loading, or not measured yet, would be
        //                  ignored, or the switch to the fast path when the app supplies the whole collection would not happen.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsInfoRequested aspect ratios refine measured items with low weight and never measured items on the regular path, and that supplying the whole collection for a regular-path request switches LinedFlowLayout to the fast path.")]
        public void VerifyItemsInfoRequestedHookRefinesRealizedAspectRatios()
        {
            const int itemCount = 400;
            const double suppliedWidth = 150.0;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new global::System.Threading.AutoResetEvent(false);
            var requests = new List<Tuple<int, int>>();
            bool supplyAll = false;
            bool armLogItem = false;
            int firstRangeEnd = int.MaxValue;
            int loggedItemIndex = -1;
            LogItemIndexCapture logCapture = null;
            MethodTraceCapture measureCapture = null;
            bool isDebugBuild = false;

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    var items = new ObservableCollection<UIElement>(Enumerable.Range(0, itemCount).Select(i => (UIElement)new Border() { MinWidth = 80.0, Height = c_lineHeight }));
                    linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    repeater = CreateScrollingRepeaterWithItems(items, linedFlowLayout, 520.0, 300.0, viewChanged, out scrollViewer);
                });

                // The handler is attached right after the first layout pass, before the asynchronous passes raise the weights
                // of the measured aspect ratios to their maximum.
                SettleLayoutGuarded(afterFirstLayoutPass: () =>
                {
                    Verify.AreEqual(-1, linedFlowLayout.RequestedRangeStartIndex, "No items info before the handler is attached.");
                    AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                    {
                        int start = args.ItemsRangeStartIndex;
                        int length = args.ItemsRangeRequestedLength;
                        requests.Add(Tuple.Create(start, length));
                        if (supplyAll)
                        {
                            args.ItemsRangeStartIndex = 0;
                            args.SetDesiredAspectRatios(Enumerable.Repeat(suppliedWidth / c_lineHeight, itemCount).ToArray());
                            return;
                        }
                        if (armLogItem && loggedItemIndex == -1 && start > firstRangeEnd)
                        {
                            // The last item of the first range after the top one has never been measured.
                            loggedItemIndex = start + length - 1;
                            LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, loggedItemIndex);
                        }
                        args.SetDesiredAspectRatios(Enumerable.Repeat(suppliedWidth / c_lineHeight, length).ToArray());
                    });
                    linedFlowLayout.InvalidateItemsInfo();
                });

                VerifyNoHandlerFailure("ItemsInfoRequested handler (top)");
                RunGuarded("Supplied at the top", () =>
                {
                    Log.Comment("Requests: " + string.Join(" ", requests.Select(r => $"[{r.Item1},{r.Item2}]")));
                    Verify.IsGreaterThan(requests.Count, 0, "ItemsInfoRequested was raised.");
                    var last = requests.Last();
                    Verify.IsLessThan(last.Item2, itemCount, "Only a part of the collection is requested (regular path).");
                    Verify.AreEqual(last.Item1, linedFlowLayout.RequestedRangeStartIndex, "RequestedRangeStartIndex is the supplied range start.");
                    Verify.AreEqual(last.Item2, linedFlowLayout.RequestedRangeLength, "RequestedRangeLength is the supplied range length.");
                    firstRangeEnd = last.Item1 + last.Item2 - 1;
                    VerifySuppliedLineMakeup(repeater, linedFlowLayout, last.Item1, firstRangeEnd, suppliedWidth, 520.0);

                    logCapture = new LogItemIndexCapture();
                    armLogItem = true;
                    requests.Clear();
                    viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, 4500, null, disableAnimation: true));
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling down.");
                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (far)");
                RunGuarded("Far", () =>
                {
                    Log.Comment("Requests after scrolling down: " + string.Join(" ", requests.Select(r => $"[{r.Item1},{r.Item2}]")) + $"; logged item {loggedItemIndex}");
                    Verify.IsGreaterThan(loggedItemIndex, firstRangeEnd, "A range after the top one was requested and its last item logged.");
                    Verify.IsLessThan(loggedItemIndex, itemCount, "The logged item is in the collection.");
                    try
                    {
                        logCapture.Check(loggedItemIndex, isDebugBuild, linedFlowLayout, "UpdateAspectRatiosWithItemsInfo");
                    }
                    finally
                    {
                        logCapture.Stop();
                        armLogItem = false;
                        LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, -1);
                    }
                    var last = requests.Last();
                    VerifySuppliedLineMakeup(repeater, linedFlowLayout, last.Item1, last.Item1 + last.Item2 - 1, suppliedWidth, 520.0);

                    // Scroll back without InvalidateItemsInfo: the regular path requests the new sized range and gets the whole collection.
                    supplyAll = true;
                    requests.Clear();
                    measureCapture = new MethodTraceCapture("MeasureOverride");
                    viewChanged.Reset(); Verify.IsTrue(scrollViewer.ChangeView(null, 0, null, disableAnimation: true));
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling back.");
                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (whole collection)");
                RunGuarded("Whole collection", () =>
                {
                    try
                    {
                        int switches = measureCapture.Count("MeasureConstrainedLinesRegularPath enabled fast path");
                        Log.Comment("Requests after scrolling back: " + string.Join(" ", requests.Select(r => $"[{r.Item1},{r.Item2}]")) + $"; regular path to fast path switches traced: {switches}");
                        Verify.AreEqual(isDebugBuild, switches > 0, "MeasureOverride reports the regular path enabled the fast path (DBG builds).");
                    }
                    finally
                    {
                        measureCapture.Stop();
                    }
                    Verify.IsGreaterThan(requests.Count, 0, "ItemsInfoRequested was raised after scrolling back.");
                    Verify.IsLessThan(requests.First().Item2, itemCount, "The layout requested a part of the collection.");
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex, "Fast path: RequestedRangeStartIndex is 0.");
                    Verify.AreEqual(itemCount, linedFlowLayout.RequestedRangeLength, "Fast path: RequestedRangeLength is the item count.");

                    var rects = GetItemRects(repeater, itemCount);
                    Rect first;
                    Verify.IsTrue(rects.TryGetValue(0, out first), "Item 0 is realized at the top.");
                    Verify.IsLessThan((double)(Math.Abs(first.X) + Math.Abs(first.Y)), 0.5, $"Item 0 is at (0,0): {FormatRect(first)}");
                    var line = rects.Where(r => Math.Abs(r.Value.Y) < 0.5 && r.Value.Height > 0.0).OrderBy(r => r.Key).ToList();
                    string description = string.Join(" ", line.Select(r => r.Key + ":" + FormatRect(r.Value)));
                    Verify.IsGreaterThanOrEqual(line.Count, 3, "The first line holds at least 3 items: " + description);
                    Verify.IsLessThanOrEqual(line.Count, 4, "The first line holds at most 4 items of the supplied ratio: " + description);
                    Verify.IsLessThan((double)(line.Max(r => r.Value.Width) - line.Min(r => r.Value.Width)), 0.5, "Equal widths for equal ratios: " + description);
                    Verify.IsLessThanOrEqual((double)(line.Max(r => r.Value.Width)), (double)(suppliedWidth + 0.5), "No item is wider than its supplied width: " + description);
                    Verify.IsLessThanOrEqual((double)(line.Sum(r => r.Value.Width)), 520.5, "The first line fits in 520px: " + description);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    logCapture?.Stop();
                    measureCapture?.Stop();
                    if (linedFlowLayout != null)
                    {
                        LayoutsTestHooks.SetLayoutLogItemIndex(linedFlowLayout, -1);
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: three windows in which no line can be displayed. (A) LineHeight 0, set before the first layout, with an
        //           unconstrained width (horizontal StackPanel), then LineHeight 50. (B) 200 items get laid out while their
        //           repeater sits 3000px below the top of a 300px ScrollViewer (outside the realization window), then the
        //           view is scrolled to the end (past the repeater), then onto the repeater. (C/D) 600 items, LineHeight 50 and
        //           LineSpacing 40 (90px line pitch) in a 20px ScrollViewer with a handler supplying the requested items info
        //           only (regular path), scrolled to 900 and then to 1410, where the viewport lies inside the spacing after
        //           line 15.
        // Expected: (A) ActualLineHeight is 0, no item is realized and the repeater desires no space; with LineHeight 50 the
        //           four items form one line separated by MinItemSpacing. (B) while the repeater is outside the realization
        //           window no item is realized and the repeater still desires the estimated height of its lines; once
        //           scrolled onto it, item 0 is at (0,0) and lines hold 5 items. (D) with no line displayed, no line is frozen;
        //           the realized items surround the viewport, are on lines (Y a multiple of 90), in index order, 100px wide;
        //           in DBG builds GetFirstAndLastDisplayedLineIndexes reports no displayed line.
        // A failure means: a LinedFlowLayout with no displayable line (zero line height, repeater scrolled out of view,
        //                  viewport inside the line spacing) could realize items nobody sees, mis-place items or crash.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayout realization when no line can be displayed: zero LineHeight, repeater outside the realization window, and viewport inside the LineSpacing gap.")]
        public void VerifyRealizationWhenNoLineIsDisplayed()
        {
            MethodTraceCapture capture = null;
            bool isDebugBuild = false;

            Action<ItemsRepeater> retire = (retired) =>
            {
                RunGuarded("Remove fixture", () => Content = null);
                IdleSynchronizer.Wait();
                RunGuarded("Detach fixture layout", () =>
                {
                    retired.Layout = null;
                    _repeaters.Remove(retired);
                });
            };

            try
            {
                // (A) LineHeight 0 with an unconstrained width.
                double[] widths = new double[] { 40.0, 60.0, 80.0, 100.0 };
                ItemsRepeater zeroRepeater = null;
                LinedFlowLayout zeroLayout = null;
                RunGuarded("Create (A)", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    zeroLayout = KeepAlive(new LinedFlowLayout() { LineHeight = 0.0, MinItemSpacing = 10.0 });
                    zeroRepeater = new ItemsRepeater() {
                        Layout = zeroLayout,
                        ItemsSource = CreateItems(widths),
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(zeroRepeater);
                    var panel = new StackPanel() { Orientation = Orientation.Horizontal };
                    panel.Children.Add(zeroRepeater);
                    Content = panel;
                });

                SettleLayoutGuarded();

                RunGuarded("(A) zero line height", () =>
                {
                    Verify.AreEqual(0.0, zeroLayout.ActualLineHeight, "ActualLineHeight is the LineHeight 0.");
                    Verify.AreEqual(0.0, zeroRepeater.DesiredSize.Width, "The repeater desires no width.");
                    Verify.AreEqual(0.0, zeroRepeater.DesiredSize.Height, "The repeater desires no height.");
                    for (int i = 0; i < widths.Length; i++)
                    {
                        Verify.IsNull(zeroRepeater.TryGetElement(i), $"Item {i} is not realized with a zero line height.");
                    }
                    zeroLayout.LineHeight = c_lineHeight;
                });

                SettleLayoutGuarded();

                RunGuarded("(A) line height 50", () =>
                {
                    Verify.AreEqual(c_lineHeight, zeroLayout.ActualLineHeight, "ActualLineHeight follows LineHeight.");
                    Verify.IsLessThan((double)(Math.Abs(zeroRepeater.DesiredSize.Width - (widths.Sum() + 3 * 10.0))), 0.5, $"One line of the items and their spacing: desired width {zeroRepeater.DesiredSize.Width}.");
                    Verify.IsLessThan((double)(Math.Abs(zeroRepeater.DesiredSize.Height - c_lineHeight)), 0.5, $"One line: desired height {zeroRepeater.DesiredSize.Height}.");
                    double x = 0.0;
                    for (int i = 0; i < widths.Length; i++)
                    {
                        Rect rect = GetItemRect(zeroRepeater, i);
                        Verify.IsLessThan((double)(Math.Abs(rect.X - x) + Math.Abs(rect.Y) + Math.Abs(rect.Width - widths[i])), 0.5, $"Item {i} at ({x},0) with width {widths[i]}: {FormatRect(rect)}");
                        x += widths[i] + 10.0;
                    }
                });

                retire(zeroRepeater);

                // (B) Repeater outside the realization window. Its items are only supplied once the repeater knows its
                // viewport, so that no layout pass ever realizes items with the initial empty viewport.
                const int outItemCount = 200;
                ItemsRepeater outRepeater = null;
                LinedFlowLayout outLayout = null;
                ScrollViewer outScrollViewer = null;
                var outViewChanged = new global::System.Threading.AutoResetEvent(false);
                Rect? outViewport = null;
                RunGuarded("Create (B)", () =>
                {
                    outLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    outRepeater = new ItemsRepeater() {
                        Layout = outLayout,
                        ItemsSource = new ObservableCollection<UIElement>(),
                        Width = 520.0,
                        HorizontalAlignment = HorizontalAlignment.Left
                    };
                    _repeaters.Add(outRepeater);
                    outRepeater.EffectiveViewportChanged += (sender, args) => outViewport = args.EffectiveViewport;
                    var stack = new StackPanel();
                    stack.Children.Add(new Border() { Height = 3000.0 });
                    stack.Children.Add(outRepeater);
                    stack.Children.Add(new Border() { Height = 3000.0 });
                    outScrollViewer = new ScrollViewer() { Content = stack, Height = 300.0, Width = 540.0 };
                    outScrollViewer.ViewChanged += (sender, args) =>
                    {
                        if (!args.IsIntermediate)
                        {
                            outViewChanged.Set();
                        }
                    };
                    Content = outScrollViewer;
                });

                SettleLayoutGuardedUntil(() => outViewport.HasValue);

                RunGuarded("(B) supply the items", () =>
                {
                    Verify.IsTrue(outViewport.HasValue, "Precondition: the repeater received its effective viewport.");
                    Log.Comment($"(B) effective viewport before the items are supplied: {FormatRect(outViewport.Value)}");
                    Verify.IsLessThan((double)(outViewport.Value.Y + outViewport.Value.Height), -2000.0, "Precondition: the viewport is far above the repeater.");
                    outRepeater.ItemsSource = CreateItems(Enumerable.Repeat(100.0, outItemCount));
                });

                SettleLayoutGuarded();

                double estimatedHeight = 0.0;
                RunGuarded("(B1) above the viewport", () =>
                {
                    for (int i = 0; i < outItemCount; i++)
                    {
                        Verify.IsNull(outRepeater.TryGetElement(i), $"Item {i} is not realized while the repeater is below the realization window.");
                    }
                    Verify.AreEqual(-1, LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(outLayout), "No first realized item.");
                    estimatedHeight = outRepeater.DesiredSize.Height;
                    Log.Comment($"(B1) desired size {outRepeater.DesiredSize.Width}x{estimatedHeight}");
                    Verify.IsGreaterThan(estimatedHeight, 0.0, "The repeater desires the estimated height of its lines.");
                    outViewChanged.Reset(); Verify.IsTrue(outScrollViewer.ChangeView(null, outScrollViewer.ScrollableHeight, null, disableAnimation: true));
                });

                Verify.IsTrue(outViewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling to the end.");
                SettleLayoutGuarded();

                RunGuarded("(B2) past the repeater", () =>
                {
                    Log.Comment($"(B2) offset {outScrollViewer.VerticalOffset}, repeater desired height {outRepeater.DesiredSize.Height}");
                    Verify.IsGreaterThan((double)outScrollViewer.VerticalOffset, (double)(3000.0 + outRepeater.DesiredSize.Height), "Precondition: the viewport is below the repeater.");
                    for (int i = 0; i < outItemCount; i++)
                    {
                        Verify.IsNull(outRepeater.TryGetElement(i), $"Item {i} is not realized while the repeater is above the realization window.");
                    }
                    Verify.AreEqual(-1, LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(outLayout), "No first realized item.");
                    Verify.IsGreaterThan((double)outRepeater.DesiredSize.Height, 0.0, "The repeater still desires the estimated height of its lines.");
                    outViewChanged.Reset(); Verify.IsTrue(outScrollViewer.ChangeView(null, 3000.0, null, disableAnimation: true));
                });

                Verify.IsTrue(outViewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling onto the repeater.");
                SettleLayoutGuarded();

                RunGuarded("(B3) on the repeater", () =>
                {
                    VerifyRealizedRangeHooks(outRepeater, outLayout, outItemCount);
                    Verify.AreEqual(0, LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(outLayout), "Item 0 is the first realized item.");
                    Rect first = GetItemRect(outRepeater, 0);
                    Verify.IsLessThan((double)(Math.Abs(first.X) + Math.Abs(first.Y)), 0.5, $"Item 0 is at (0,0) in the repeater: {FormatRect(first)}");
                    var lines = GetLineOfItems(outRepeater, 10, c_lineHeight);
                    Log.Comment("(B3) lines of items 0..9: " + string.Join(",", lines));
                    for (int i = 0; i < 10; i++)
                    {
                        Verify.AreEqual(i / 5, lines[i], $"Item {i} is on line {i / 5} (5 items of 100px per 520px line).");
                    }
                });

                retire(outRepeater);

                // (C/D) Viewport inside the LineSpacing gap, regular path with items info.
                const int gapItemCount = 600;
                const double linePitch = c_lineHeight + 40.0;
                const double gapViewportHeight = 20.0;
                ItemsRepeater gapRepeater = null;
                LinedFlowLayout gapLayout = null;
                ScrollViewer gapScrollViewer = null;
                var gapViewChanged = new global::System.Threading.AutoResetEvent(false);
                int gapRequests = 0;
                RunGuarded("Create (C)", () =>
                {
                    gapLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight, LineSpacing = 40.0 });
                    gapRepeater = CreateScrollingRepeaterWithItems(CreateItems(Enumerable.Repeat(100.0, gapItemCount)), gapLayout, 520.0, gapViewportHeight, gapViewChanged, out gapScrollViewer);
                    AddGuardedItemsInfoRequested(gapLayout, args =>
                    {
                        gapRequests++;
                        SetAspectRatios(args, i => 100.0);
                    });
                });

                SettleLayoutGuarded();

                RunGuarded("(C) scroll to 900", () => { gapViewChanged.Reset(); Verify.IsTrue(gapScrollViewer.ChangeView(null, 900.0, null, disableAnimation: true)); });
                Verify.IsTrue(gapViewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling to 900.");
                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (C)");
                RunGuarded("(C) at 900", () =>
                {
                    Log.Comment($"(C) offset {gapScrollViewer.VerticalOffset}, requests {gapRequests}, requested {gapLayout.RequestedRangeStartIndex}+{gapLayout.RequestedRangeLength}, frozen {LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(gapLayout)}..{LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(gapLayout)}");
                    Verify.IsGreaterThan(gapRequests, 0, "ItemsInfoRequested was raised.");
                    Verify.IsGreaterThanOrEqual(gapLayout.RequestedRangeStartIndex, 0, "Regular path with items info.");
                    Verify.IsLessThan(gapLayout.RequestedRangeLength, gapItemCount, "Only a part of the collection is supplied (regular path).");
                    Verify.IsGreaterThanOrEqual(LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(gapLayout), 0, "A displayed line is frozen at 900.");
                    capture = new MethodTraceCapture("GetFirstAndLastDisplayedLineIndexes");
                    gapViewChanged.Reset(); Verify.IsTrue(gapScrollViewer.ChangeView(null, 1410.0, null, disableAnimation: true));
                });

                Verify.IsTrue(gapViewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged after scrolling to 1410.");
                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (D)");
                RunGuarded("(D) viewport in the line spacing", () =>
                {
                    int noDisplayedLineTraces = capture.Count("(displayedLines, -1, -1)");
                    capture.Stop();
                    double offset = gapScrollViewer.VerticalOffset;
                    double offsetInPitch = offset - linePitch * Math.Floor(offset / linePitch);
                    int firstFrozen = LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(gapLayout);
                    int lastFrozen = LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(gapLayout);
                    Log.Comment($"(D) offset {offset} ({offsetInPitch} into a line pitch), frozen {firstFrozen}..{lastFrozen}, traces without a displayed line {noDisplayedLineTraces} (DBG build: {isDebugBuild})");
                    Verify.IsTrue(offsetInPitch >= c_lineHeight - 0.5 && offsetInPitch + gapViewportHeight <= linePitch + 0.5, $"Precondition: the viewport [{offset}, {offset + gapViewportHeight}] lies inside a line spacing.");
                    Verify.AreEqual(isDebugBuild, noDisplayedLineTraces > 0, "GetFirstAndLastDisplayedLineIndexes reports no displayed line (DBG builds).");
                    Verify.AreEqual(-1, firstFrozen, "No line is frozen when no line is displayed.");
                    Verify.AreEqual(-1, lastFrozen, "No line is frozen when no line is displayed.");

                    var rects = GetItemRects(gapRepeater, gapItemCount).Where(r => r.Value.Height > 0.0).ToDictionary(r => r.Key, r => r.Value);
                    Verify.IsGreaterThan(rects.Count, 0, "Items are arranged.");
                    var indexes = rects.Keys.OrderBy(i => i).ToList();
                    Log.Comment($"(D) arranged items {indexes.First()}..{indexes.Last()}");
                    Verify.AreEqual(indexes.Count, indexes.Last() - indexes.First() + 1, "The arranged items are contiguous.");
                    for (int k = 0; k < indexes.Count; k++)
                    {
                        var rect = rects[indexes[k]];
                        double line = rect.Y / linePitch;
                        Verify.IsLessThan(Math.Abs(line - Math.Round(line)) * linePitch, 0.5, $"Item {indexes[k]} {FormatRect(rect)} is on a line.");
                        Verify.IsLessThan((double)(Math.Abs(rect.Width - 100.0) + Math.Abs(rect.Height - c_lineHeight)), 0.5, $"Item {indexes[k]} {FormatRect(rect)} has its supplied 100px width.");
                        if (k > 0)
                        {
                            var previous = rects[indexes[k - 1]];
                            bool sameLine = Math.Abs(previous.Y - rect.Y) < 0.5;
                            Verify.IsTrue(sameLine ? rect.X > previous.X : rect.Y > previous.Y, $"Item {indexes[k]} {FormatRect(rect)} follows item {indexes[k - 1]} {FormatRect(previous)}.");
                        }
                    }
                    Verify.IsTrue(rects.Values.Any(r => r.Y + r.Height <= offset + 0.5), "A realized line ends before the viewport.");
                    Verify.IsTrue(rects.Values.Any(r => r.Y >= offset + gapViewportHeight - 0.5), "A realized line starts after the viewport.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    capture?.Stop();
                    Content = null;
                });
                IdleSynchronizer.Wait();
                RemoveHandlersAndDetachLayouts();
            }
        }

        // Scenario: 600 items of 100px on the fast path (the handler supplies every aspect ratio) in a repeater hosted by a
        //           300px Grid without any ScrollViewer or ScrollPresenter (no scroll anchor provider); item 500, far below the
        //           realized lines, is made an anchor with GetOrCreateElement and brought into view.
        // Expected: while item 500 is the anchor the realized items are centered around it (item 0 is not realized); once the
        //           bring-into-view is over nothing suggests an anchor anymore, and after a bounded number of layout passes
        //           the realization window returns to the top: item 0 is realized, item 500 is not, and the top lines are
        //           arranged exactly as before. In DBG builds EnsureItemRangeFastPath reports at least 10 passes forced to
        //           count down the anchor retention.
        // A failure means: after bringing an item into view without a scroller, a LinedFlowLayout could keep its realized
        //                  items around a stale anchor and leave the visible lines empty.
        [TestMethod]
        [TestProperty("Description", "Verifies that on the LinedFlowLayout fast path a disconnected anchor made by GetOrCreateElement and brought into view without a scroller is released after a bounded number of passes, returning realization to the viewport.")]
        public void VerifyFastPathReleasesDisconnectedAnchorAfterBringIntoView()
        {
            const int itemCount = 600;
            const int anchorIndex = 500;
            ItemsRepeater repeater = null;
            LinedFlowLayout linedFlowLayout = null;
            Dictionary<int, Rect> topRects = null;
            MethodTraceCapture capture = null;
            bool isDebugBuild = false;
            int requests = 0;

            try
            {
                RunGuarded("Create", () =>
                {
                    isDebugBuild = IsDebugBuild();
                    linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
                    repeater = new ItemsRepeater() {
                        Layout = linedFlowLayout,
                        ItemsSource = CreateItems(Enumerable.Repeat(100.0, itemCount)),
                        Width = 520.0,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    _repeaters.Add(repeater);
                    AddGuardedItemsInfoRequested(linedFlowLayout, args =>
                    {
                        requests++;
                        args.ItemsRangeStartIndex = 0;
                        args.SetDesiredAspectRatios(Enumerable.Repeat(100.0 / c_lineHeight, itemCount).ToArray());
                    });
                    var host = new Grid() { Height = 300.0, VerticalAlignment = VerticalAlignment.Top };
                    host.Children.Add(repeater);
                    Content = host;
                });

                SettleLayoutGuarded();

                VerifyNoHandlerFailure("ItemsInfoRequested handler (top)");
                RunGuarded("At the top", () =>
                {
                    Verify.IsGreaterThan(requests, 0, "ItemsInfoRequested was raised.");
                    Verify.AreEqual(0, linedFlowLayout.RequestedRangeStartIndex, "Fast path: RequestedRangeStartIndex is 0.");
                    Verify.AreEqual(itemCount, linedFlowLayout.RequestedRangeLength, "Fast path: RequestedRangeLength is the item count.");
                    Verify.IsNotNull(repeater.TryGetElement(0), "Item 0 is realized at the top.");
                    Verify.IsNull(repeater.TryGetElement(anchorIndex), $"Item {anchorIndex} is not realized at the top.");
                    topRects = GetItemRects(repeater, 15);
                    Verify.AreEqual(15, topRects.Count, "The first three lines are realized.");
                    for (int i = 0; i < 15; i++)
                    {
                        Verify.IsLessThan((double)(Math.Abs(topRects[i].Y - (i / 5) * c_lineHeight)), 0.5, $"Item {i} {FormatRect(topRects[i])} is on line {i / 5}.");
                    }
                });

                // GetOrCreateElement, the layout pass and the bring-into-view request run in one callback: the made anchor is
                // only released by the rendering tick that follows the bring-into-view request.
                RunGuarded("Make and bring the anchor into view", () =>
                {
                    capture = new MethodTraceCapture("EnsureItemRangeFastPath");
                    var anchor = repeater.GetOrCreateElement(anchorIndex);
                    try
                    {
                        Content.UpdateLayout();
                    }
                    catch (Exception e) when (!(e is VerifyFailureException))
                    {
                        Content = null;
                        throw;
                    }
                    Verify.AreSame(anchor, repeater.TryGetElement(anchorIndex), "The anchor element is realized.");
                    Verify.IsNull(repeater.TryGetElement(0), "The realized items are centered around the disconnected anchor.");
                    Rect anchorRect = LayoutInformation.GetLayoutSlot((FrameworkElement)anchor);
                    Log.Comment($"Anchor {anchorIndex}: {FormatRect(anchorRect)}; realized {LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout)}..{LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout)}");
                    Verify.IsLessThan((double)(Math.Abs(anchorRect.Y - (anchorIndex / 5) * c_lineHeight) + Math.Abs(anchorRect.X)), 0.5, $"The anchor is arranged at the start of line {anchorIndex / 5}.");
                    anchor.StartBringIntoView(new BringIntoViewOptions() { AnimationDesired = false });
                });

                SettleLayoutGuardedUntil(() => repeater.TryGetElement(0) != null && repeater.TryGetElement(anchorIndex) == null);

                VerifyNoHandlerFailure("ItemsInfoRequested handler (released)");
                RunGuarded("Anchor released", () =>
                {
                    int forcedPasses = 0;
                    try
                    {
                        forcedPasses = capture.Count("Forcing layout pass to decrement m_anchorIndexRetentionCountdown");
                    }
                    finally
                    {
                        capture.Stop();
                    }
                    Log.Comment($"Realized {LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout)}..{LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout)}; anchor retention passes traced: {forcedPasses} (DBG build: {isDebugBuild})");
                    Verify.IsNotNull(repeater.TryGetElement(0), "Item 0 is realized again once the anchor is released.");
                    Verify.IsNull(repeater.TryGetElement(anchorIndex), $"Item {anchorIndex} is no longer realized.");
                    var rects = GetItemRects(repeater, 15);
                    VerifyRects(topRects, rects, "Top lines after the anchor is released");
                    if (isDebugBuild)
                    {
                        Verify.IsGreaterThanOrEqual(forcedPasses, 10, "EnsureItemRangeFastPath counted the anchor retention down over forced layout passes.");
                    }
                    else
                    {
                        Verify.AreEqual(0, forcedPasses, "No anchor retention diagnostics outside DBG builds.");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    capture?.Stop();
                    Content = null;
                });
                IdleSynchronizer.Wait();
                RemoveHandlersAndDetachLayouts();
            }
        }

        private ItemsRepeater CreateScrollingRepeaterWithItems(IList<UIElement> items, LinedFlowLayout linedFlowLayout, double repeaterWidth, double viewportHeight, global::System.Threading.AutoResetEvent viewChanged, out ScrollViewer scrollViewer)
        {
            var repeater = new ItemsRepeater() {
                Layout = linedFlowLayout,
                ItemsSource = items,
                Width = repeaterWidth
            };
            _repeaters.Add(repeater);
            scrollViewer = new ScrollViewer() { Content = repeater, Height = viewportHeight, Width = repeaterWidth + 20.0 };
            scrollViewer.ViewChanged += (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };
            Content = scrollViewer;
            return repeater;
        }

        private void VerifyLockedLine(ItemsRepeater repeater, LinedFlowLayout linedFlowLayout, int lockedLine, int itemsUnlockedCount, string context)
        {
            Verify.AreEqual(0, itemsUnlockedCount, context + ": nothing is unlocked.");
            var rects = GetItemRects(repeater, 60);
            for (int i = 6; i <= 8; i++)
            {
                Verify.IsTrue(rects.ContainsKey(i), $"{context}: item {i} is realized.");
                Verify.IsLessThan((double)(Math.Abs(rects[i].Y - lockedLine * c_lineHeight)), 1.0, $"{context}: item {i} stays on line {lockedLine}.");
            }
            VerifyLinesConsistent(linedFlowLayout, rects, 0.0, 300.0, 60);
        }

        // Checks that realized items are on lines, ordered by index (left to right on a line, lines top to bottom) and
        // cover the viewport [offset, offset + viewportHeight).
        // Realized items the layout has not arranged (empty layout slot, e.g. items realized ahead of the sized lines) are
        // logged and must lie outside the frozen range and outside the run of displayed items; the line checks apply to the
        // arranged items.
        private static void VerifyLinesConsistent(LinedFlowLayout linedFlowLayout, Dictionary<int, Rect> allRects, double offset, double viewportHeight, int itemCount)
        {
            int firstFrozen = LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(linedFlowLayout);
            int lastFrozen = LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(linedFlowLayout);
            var unarranged = allRects.Where(r => r.Value.Width == 0.0 && r.Value.Height == 0.0).Select(r => r.Key).OrderBy(i => i).ToList();
            if (unarranged.Count > 0)
            {
                Log.Comment($"Realized items without a layout slot: {string.Join(",", unarranged)} (frozen {firstFrozen}..{lastFrozen}, realized {allRects.Keys.Min()}..{allRects.Keys.Max()})");
            }
            foreach (int index in unarranged)
            {
                Verify.IsTrue(index < firstFrozen || index > lastFrozen, $"Item {index}, which has an empty (unarranged) layout slot, lies outside the frozen range {firstFrozen}..{lastFrozen}.");
            }
            var rects = allRects.Where(r => !unarranged.Contains(r.Key)).ToDictionary(r => r.Key, r => r.Value);
            Verify.IsGreaterThan(rects.Count, 0, "Items are realized.");
            var displayed = rects.Where(r => r.Value.Y < offset + viewportHeight && r.Value.Y + r.Value.Height > offset).Select(r => r.Key).ToList();
            if (displayed.Count > 0)
            {
                foreach (int index in unarranged)
                {
                    Verify.IsFalse(index >= displayed.Min() && index <= displayed.Max(), $"Item {index} between the displayed items {displayed.Min()}..{displayed.Max()} has an empty (unarranged) layout slot.");
                }
            }
            var indexes = rects.Keys.OrderBy(i => i).ToList();
            Verify.AreEqual(indexes.Count, indexes.Last() - indexes.First() + 1, "The realized items are contiguous.");
            for (int k = 0; k < indexes.Count; k++)
            {
                var rect = rects[indexes[k]];
                double line = rect.Y / c_lineHeight;
                Verify.IsLessThan(Math.Abs(line - Math.Round(line)), 0.02, $"Item {indexes[k]} is on a line.");
                if (k > 0)
                {
                    var previous = rects[indexes[k - 1]];
                    bool sameLine = Math.Abs(previous.Y - rect.Y) < 0.5;
                    Verify.IsTrue(sameLine ? rect.X > previous.X : rect.Y > previous.Y,
                        $"Item {indexes[k]} {FormatRect(rect)} follows item {indexes[k - 1]} {FormatRect(previous)}.");
                }
            }
            double top = rects.Values.Min(r => r.Y);
            double bottom = rects.Values.Max(r => r.Y + r.Height);
            if (indexes.First() > 0)
            {
                Verify.IsLessThanOrEqual(top, offset + 0.5, "The realized items start at or before the viewport.");
            }
            if (indexes.Last() < itemCount - 1)
            {
                Verify.IsGreaterThanOrEqual(bottom, offset + viewportHeight - 0.5, "The realized items reach the end of the viewport.");
            }
        }

        private static string FormatRect(Rect rect)
        {
            return string.Format(global::System.Globalization.CultureInfo.InvariantCulture, "({0},{1} {2}x{3})", rect.X, rect.Y, rect.Width, rect.Height);
        }

        private static void VerifyAverageItemsPerLine(LinedFlowLayout linedFlowLayout, double expectedRaw, double power, string context)
        {
            double raw = LayoutsTestHooks.GetLinedFlowLayoutRawAverageItemsPerLine(linedFlowLayout);
            double snapped = LayoutsTestHooks.GetLinedFlowLayoutSnappedAverageItemsPerLine(linedFlowLayout);
            Log.Comment($"{context}: raw {raw}, snapped {snapped}");
            Verify.IsLessThan(Math.Abs(raw - expectedRaw), 0.01, $"{context}: raw average items per line");
            // The snapped value is the power of 'power' closest to the raw value.
            double exponent = Math.Round(Math.Log(snapped) / Math.Log(power));
            Verify.IsLessThan(Math.Abs(Math.Pow(power, exponent) - snapped), 1e-9, $"{context}: the snapped value is a power of {power}");
            double below = Math.Pow(power, Math.Floor(Math.Log(raw) / Math.Log(power)));
            double above = below * power;
            double closest = Math.Abs(above - raw) <= Math.Abs(below - raw) ? above : below;
            Verify.IsLessThan(Math.Abs(snapped - closest), 1e-9, $"{context}: the snapped value is the closest power to the raw value");
        }

        // SnapToPower reports the value it snaps ("(value, ") in DBG builds, and only for a divider other than the default
        // 1.1 also the divider ("(valuePower, ") and the logarithms it uses ("(dividerLog, ", "(valueLog, ").
        private static void VerifySnapToPowerDiagnostics(MethodTraceCapture capture, bool isDebugBuild, bool expectDividerDiagnostics, string context)
        {
            Log.Comment($"{context}: SnapToPower traces {capture.Total}: value {capture.Count("(value, ")}, valuePower {capture.Count("(valuePower, ")}, dividerLog {capture.Count("(dividerLog, ")}, valueLog {capture.Count("(valueLog, ")}");
            if (!isDebugBuild)
            {
                Verify.AreEqual(0, capture.Total, context + ": no SnapToPower diagnostics outside DBG builds.");
                return;
            }

            Verify.IsGreaterThan(capture.Count("(value, "), 0, context + ": SnapToPower ran during the layout passes.");
            foreach (string marker in new[] { "(valuePower, ", "(dividerLog, ", "(valueLog, " })
            {
                if (expectDividerDiagnostics)
                {
                    Verify.IsGreaterThan(capture.Count(marker), 0, $"{context}: SnapToPower reports {marker.Trim('(', ',', ' ')} for a non-default divider.");
                }
                else
                {
                    Verify.AreEqual(0, capture.Count(marker), $"{context}: SnapToPower does not report {marker.Trim('(', ',', ' ')} for the default divider.");
                }
            }
        }

        private static void VerifyRealizedRangeHooks(ItemsRepeater repeater, LinedFlowLayout linedFlowLayout, int itemCount)
        {
            var realized = Enumerable.Range(0, itemCount).Where(i => repeater.TryGetElement(i) != null).ToList();
            int first = LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout);
            int last = LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout);
            Log.Comment($"Realized hooks: {first}..{last}; realized elements: {realized.First()}..{realized.Last()} ({realized.Count})");
            Verify.AreEqual(realized.First(), first, "First realized item.");
            Verify.AreEqual(realized.Last(), last, "Last realized item.");
            Verify.AreEqual(last - first + 1, realized.Count, "The realized range is contiguous.");
        }

        private static void VerifyFrozenRangeHooks(ItemsRepeater repeater, LinedFlowLayout linedFlowLayout, int itemCount, double scrollOffset, double viewportHeight)
        {
            int firstFrozen = LayoutsTestHooks.GetLinedFlowLayoutFirstFrozenItemIndex(linedFlowLayout);
            int lastFrozen = LayoutsTestHooks.GetLinedFlowLayoutLastFrozenItemIndex(linedFlowLayout);
            Log.Comment($"Frozen hooks: {firstFrozen}..{lastFrozen} at offset {scrollOffset}");
            Verify.IsGreaterThanOrEqual(firstFrozen, LayoutsTestHooks.GetLayoutFirstRealizedItemIndex(linedFlowLayout), "Frozen items are realized.");
            Verify.IsLessThanOrEqual(lastFrozen, LayoutsTestHooks.GetLayoutLastRealizedItemIndex(linedFlowLayout), "Frozen items are realized.");
            Verify.IsLessThan(firstFrozen, lastFrozen);

            var firstRect = GetItemRect(repeater, firstFrozen);
            var lastRect = GetItemRect(repeater, lastFrozen);
            Verify.IsLessThanOrEqual((double)firstRect.Y, (double)scrollOffset, "The frozen range starts on or before the first displayed line.");
            Verify.IsGreaterThanOrEqual((double)(lastRect.Y + c_lineHeight), (double)(scrollOffset + viewportHeight), "The frozen range ends on or after the last displayed line.");
            if (firstFrozen > 0 && repeater.TryGetElement(firstFrozen - 1) != null)
            {
                Verify.IsLessThan((double)(GetItemRect(repeater, firstFrozen - 1).Y), (double)firstRect.Y, "The item before the first frozen item is on an earlier line.");
            }
            if (lastFrozen + 1 < itemCount && repeater.TryGetElement(lastFrozen + 1) != null)
            {
                Verify.IsGreaterThan((double)(GetItemRect(repeater, lastFrozen + 1).Y), (double)lastRect.Y, "The item after the last frozen item is on a later line.");
            }
        }

        private static Rect GetItemRect(ItemsRepeater repeater, int index)
        {
            var element = repeater.TryGetElement(index) as FrameworkElement;
            Verify.IsNotNull(element, $"Item {index} is realized.");
            return Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(element);
        }

        private static Dictionary<int, Rect> GetItemRects(ItemsRepeater repeater, int itemCount)
        {
            var rects = new Dictionary<int, Rect>();
            for (int i = 0; i < itemCount; i++)
            {
                var element = repeater.TryGetElement(i) as FrameworkElement;
                if (element != null)
                {
                    rects[i] = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(element);
                }
            }
            return rects;
        }

        private static void VerifyRects(Dictionary<int, Rect> expected, Dictionary<int, Rect> actual, string context)
        {
            Verify.AreEqual(expected.Count, actual.Count, context + ": realized item count");
            foreach (var entry in expected)
            {
                Rect rect;
                Verify.IsTrue(actual.TryGetValue(entry.Key, out rect), $"{context}: item {entry.Key} is realized.");
                Verify.IsLessThan(
                    (double)(Math.Abs(rect.X - entry.Value.X) + Math.Abs(rect.Y - entry.Value.Y) + Math.Abs(rect.Width - entry.Value.Width) + Math.Abs(rect.Height - entry.Value.Height)),
                    0.5,
                    $"{context}: item {entry.Key} expected {entry.Value} actual {rect}");
            }
        }

        private static void VerifySameItemRects(ItemsRepeater expected, ItemsRepeater actual, int itemCount, string context)
        {
            var expectedRects = GetItemRects(expected, itemCount);
            Verify.IsGreaterThan(expectedRects.Count, 0, context + ": items are realized.");
            VerifyRects(expectedRects, GetItemRects(actual, itemCount), context);
        }

        private static int[] GetLineOfItems(ItemsRepeater repeater, int itemCount, double lineHeight)
        {
            var lines = new int[itemCount];
            for (int i = 0; i < itemCount; i++)
            {
                var rect = GetItemRect(repeater, i);
                lines[i] = (int)Math.Round(rect.Y / lineHeight);
            }
            return lines;
        }

        private ItemsRepeater CreateScrollingRepeater(IEnumerable<double> itemWidths, double repeaterWidth, double viewportHeight, global::System.Threading.AutoResetEvent viewChanged, out LinedFlowLayout linedFlowLayout, out ScrollViewer scrollViewer)
        {
            linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
            return CreateScrollingRepeaterWithItems(CreateItems(itemWidths), linedFlowLayout, repeaterWidth, viewportHeight, viewChanged, out scrollViewer);
        }

        // The log item index and other DBG-only diagnostics are only implemented in DBG builds.
        private static bool IsDebugBuild()
        {
            RepeaterTestHooks.SetLogItemIndex(int.MaxValue);
            try
            {
                return RepeaterTestHooks.GetLogItemIndex() == int.MaxValue;
            }
            finally
            {
                RepeaterTestHooks.SetLogItemIndex(-1);
            }
        }

        // Like SettleLayout, but a product exception thrown by a layout pass becomes a test failure with its message instead
        // of an unhandled exception on the UI thread (which would take down te.processhost). afterFirstLayoutPass runs on the
        // UI thread in the same callback as the first UpdateLayout, so no dispatcher callback (timer tick) can run between them.
        private void SettleLayoutGuarded(Action afterFirstLayoutPass = null)
        {
            for (int pass = 0; pass < 3; pass++)
            {
                RunGuarded("Layout pass", () =>
                {
                    try
                    {
                        Content.UpdateLayout();
                    }
                    catch (Exception e) when (!(e is VerifyFailureException))
                    {
                        // Take the failing content out of the tree in this callback, so that the next frame does not lay it
                        // out again outside of any guard (which would take down te.processhost).
                        Content = null;
                        throw;
                    }

                    if (pass == 0)
                    {
                        afterFirstLayoutPass?.Invoke();
                    }
                });
                IdleSynchronizer.Wait();
            }
        }

        private void SettleLayoutGuardedUntil(Func<bool> condition)
        {
            bool isMet = false;

            for (int round = 0; round < 5 && !isMet; round++)
            {
                SettleLayoutGuarded();
                RunGuarded("Condition", () => isMet = condition());
            }
        }

        // First exception thrown by a guarded event handler of the current test. Handlers never call Verify: exceptions are
        // recorded here and reported on the test thread by VerifyNoHandlerFailure once the layout has settled.
        private Exception _handlerFailure;
        private readonly List<Action> _handlerCleanups = new List<Action>();

        // Must be called on the UI thread. The handler is removed by RemoveHandlersAndDetachLayouts.
        private void AddGuardedItemsInfoRequested(LinedFlowLayout layout, Action<LinedFlowLayoutItemsInfoRequestedEventArgs> body)
        {
            LinedFlowLayoutItemsInfoRequestedHandler handler = (sender, args) =>
            {
                try
                {
                    body(args);
                }
                catch (Exception e)
                {
                    if (_handlerFailure == null)
                    {
                        _handlerFailure = e;
                    }
                }
            };
            layout.ItemsInfoRequested += handler;
            _handlerCleanups.Add(() => layout.ItemsInfoRequested -= handler);
        }

        // Must be called on the UI thread. The handler is removed by RemoveHandlersAndDetachLayouts.
        private void AddItemsUnlockedHandler(LinedFlowLayout layout, Action onUnlocked)
        {
            LinedFlowLayoutObjectHandler handler = (sender, args) =>
            {
                try
                {
                    onUnlocked();
                }
                catch (Exception e)
                {
                    if (_handlerFailure == null)
                    {
                        _handlerFailure = e;
                    }
                }
            };
            layout.ItemsUnlocked += handler;
            _handlerCleanups.Add(() => layout.ItemsUnlocked -= handler);
        }

        // Must be called on the UI thread. Raised when the layout asks its host for a new measure pass (Layout.MeasureInvalidated).
        // The handler is removed by RemoveHandlersAndDetachLayouts.
        private void AddMeasureInvalidatedHandler(Layout layout, Action onInvalidated)
        {
            LayoutObjectHandler handler = (sender, args) =>
            {
                try
                {
                    onInvalidated();
                }
                catch (Exception e)
                {
                    if (_handlerFailure == null)
                    {
                        _handlerFailure = e;
                    }
                }
            };
            layout.MeasureInvalidated += handler;
            _handlerCleanups.Add(() => layout.MeasureInvalidated -= handler);
        }

        // Called on the test thread after the layout has settled.
        private void VerifyNoHandlerFailure(string context)
        {
            Exception failure = _handlerFailure;
            Verify.IsNull(failure, failure == null ? context + ": no handler exception." :
                $"{context}: handler threw {failure.GetType().Name} HResult=0x{failure.HResult:X8}: {failure}");
        }

        // Removes the handlers added by the current test, resets the recorded handler failure and detaches the layouts.
        private void RemoveHandlersAndDetachLayouts()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var cleanup in _handlerCleanups)
                {
                    cleanup();
                }
                _handlerCleanups.Clear();
                _handlerFailure = null;
                DetachLayoutsCore();
            });
        }

        // Captures the LinedFlowLayout diagnostics reported for the item selected with LayoutsTestHooks.SetLayoutLogItemIndex.
        // Those traces have the form "<method>[0x<layout>](logItemIndexDbg, <index>)" and are only produced in DBG builds while
        // the LinedFlowLayout debug output is on. Create, Check and Stop on the UI thread.
        private sealed class LogItemIndexCapture
        {
            private const string c_marker = "(logItemIndexDbg, ";
            private readonly List<string> _messages = new List<string>();
            private readonly ObjectMUXControlsTestHooksLoggingMessageHandler _handler;
            private bool _stopped;

            public LogItemIndexCapture()
            {
                _handler = (sender, args) =>
                {
                    string message = args.Message;
                    if (message != null && message.Contains(c_marker))
                    {
                        _messages.Add(message.Trim());
                    }
                };
                MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: false);
                MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: false);
                MUXControlsTestHooks.LoggingMessage += _handler;
            }

            // requiredMethod is a LinedFlowLayout method with an item-gated logItemIndexDbg trace on the scenario's code path:
            // a trace from it naming the configured index shows that the gated branch ran while that index was set. Traces
            // print the configured index, not the processed item, so the gate itself is checked by CheckNoGatedTraces with an
            // index that no item has.
            public void Check(int logItemIndex, bool isDebugBuild, LinedFlowLayout layout, string requiredMethod)
            {
                string expectedIndex = c_marker + logItemIndex.ToString(global::System.Globalization.CultureInfo.InvariantCulture) + ")";
                Log.Comment($"logItemIndexDbg traces ({_messages.Count}): {string.Join(" | ", _messages.Take(10))}");
                if (isDebugBuild)
                {
                    Verify.AreEqual(logItemIndex, LayoutsTestHooks.GetLayoutLogItemIndex(layout), "The layout keeps the log item index while it is laid out.");
                    Verify.IsGreaterThan(_messages.Count, 0, "The logged item's diagnostics are reported.");
                    Verify.AreEqual(_messages.Count, _messages.Count(m => m.Contains(expectedIndex)), "Every captured trace names the configured log item " + logItemIndex + ".");
                    Verify.IsTrue(_messages.Any(m => m.Contains("::" + requiredMethod) && m.Contains(expectedIndex)),
                        $"{requiredMethod} reported the configured log item {logItemIndex}.");
                }
                else
                {
                    Verify.AreEqual(0, _messages.Count, "No log item diagnostics outside DBG builds.");
                }
            }

            // With a log item index that no item has, item-gated branches (such as gatedMethod's) must report nothing.
            public void CheckNoGatedTraces(int controlIndex, string gatedMethod)
            {
                Log.Comment($"logItemIndexDbg traces for the control index {controlIndex} ({_messages.Count}): {string.Join(" | ", _messages.Take(10))}");
                Verify.AreEqual(0, _messages.Count(m => m.Contains("::" + gatedMethod)), $"{gatedMethod} reports nothing for the index {controlIndex} that no item has.");
                Verify.AreEqual(0, _messages.Count, $"No item-gated diagnostics are reported for the index {controlIndex} that no item has.");
            }

            public void Stop()
            {
                if (!_stopped)
                {
                    _stopped = true;
                    MUXControlsTestHooks.LoggingMessage -= _handler;
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                }
            }
        }

        // Captures the LinedFlowLayout info and verbose diagnostics reported by one method ("LinedFlowLayout::<method>[...]").
        // Create, query and Stop on the UI thread.
        private sealed class MethodTraceCapture
        {
            private readonly List<string> _messages = new List<string>();
            private readonly ObjectMUXControlsTestHooksLoggingMessageHandler _handler;
            private bool _stopped;

            public MethodTraceCapture(string method)
            {
                string filter = "::" + method;
                _handler = (sender, args) =>
                {
                    string message = args.Message;
                    if (message != null && message.Contains(filter))
                    {
                        _messages.Add(message.Trim());
                    }
                };
                MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: true);
                MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: true, isLoggingVerboseLevel: true);
                MUXControlsTestHooks.LoggingMessage += _handler;
            }

            public int Count(string marker)
            {
                return _messages.Count(m => m.Contains(marker));
            }

            public int Total
            {
                get { return _messages.Count; }
            }

            public void Clear()
            {
                _messages.Clear();
            }

            public void Stop()
            {
                if (!_stopped)
                {
                    _stopped = true;
                    MUXControlsTestHooks.LoggingMessage -= _handler;
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType("LinedFlowLayout", isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                }
            }
        }

        // An item that records the available sizes it is measured with and has no content of its own (its desired size
        // comes from its MinWidth/Width/Height).
        private partial class MeasureRecordingPanel : Panel
        {
            public List<Size> AvailableSizes { get; } = new List<Size>();

            protected override Size MeasureOverride(Size availableSize)
            {
                AvailableSizes.Add(availableSize);
                return new Size(0, 0);
            }
        }

        // An item whose desired width depends on the width it is measured with, like wrapped text: NaturalWidth when the
        // available width is unconstrained, and 4px less than any finite available width.
        private partial class WidthTrackingPanel : Panel
        {
            private double _naturalWidth;

            public double NaturalWidth
            {
                get { return _naturalWidth; }
                set
                {
                    _naturalWidth = value;
                    InvalidateMeasure();
                }
            }

            protected override Size MeasureOverride(Size availableSize)
            {
                double width = double.IsInfinity(availableSize.Width) ? _naturalWidth : Math.Max(0.0, availableSize.Width - 4.0);
                return new Size((float)width, 0.0f);
            }
        }

        // Hosts a layout through a NonVirtualizingLayout: a VirtualizingLayout such as LinedFlowLayout then receives a
        // VirtualizingLayoutContext adapting the NonVirtualizingLayoutContext (infinite realization rect).
        private partial class LinedFlowLayoutHostingLayout : NonVirtualizingLayout
        {
            private readonly Layout _inner;

            public LinedFlowLayoutHostingLayout(Layout inner)
            {
                _inner = inner;
            }

            protected override void InitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                _inner.InitializeForContext(context);
            }

            protected override void UninitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                _inner.UninitializeForContext(context);
            }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                return _inner.Measure(context, availableSize);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                return _inner.Arrange(context, finalSize);
            }
        }


        private static void SetAspectRatios(LinedFlowLayoutItemsInfoRequestedEventArgs args, Func<int, double> widthOf)
        {
            int start = args.ItemsRangeStartIndex;
            int length = args.ItemsRangeRequestedLength;
            var ratios = new double[length];
            for (int i = 0; i < length; i++)
            {
                ratios[i] = widthOf(start + i) / c_lineHeight;
            }
            args.SetDesiredAspectRatios(ratios);
        }

        // Product concern PC-LFL-TIMER: a LinedFlowLayout whose asynchronous measure timer was created crashes the
        // process when it is destroyed off the UI thread (e.g. released by the .NET finalizer): ~LinedFlowLayout calls
        // DispatcherTimer.IsEnabled, which throws and terminates the process. Layouts that run layout passes in these
        // tests are kept alive for the lifetime of the test process so that unrelated tests are not taken down by that
        // crash; the defect itself is exercised by VerifyReleasingLinedFlowLayoutWithRunningMeasureTimerDoesNotCrash.
        private static readonly List<LinedFlowLayout> s_layoutsKeptAlive = new List<LinedFlowLayout>();

        private static LinedFlowLayout KeepAlive(LinedFlowLayout linedFlowLayout)
        {
            s_layoutsKeptAlive.Add(linedFlowLayout);
            return linedFlowLayout;
        }

        private readonly List<ItemsRepeater> _repeaters = new List<ItemsRepeater>();

        // LinedFlowLayout runs a DispatcherTimer for asynchronous measure passes. Detach the layouts on the UI thread
        // at the end of each test so their timers are stopped before the next test starts (see PC-LFL-TIMER).
        private void DetachLayouts()
        {
            RunOnUIThread.Execute(() => DetachLayoutsCore());
        }

        private void DetachLayoutsCore()
        {
            foreach (var repeater in _repeaters)
            {
                repeater.Layout = null;
            }
            _repeaters.Clear();
        }

        private ItemsRepeater CreateRepeater(IEnumerable<double> itemWidths, double repeaterWidth, out LinedFlowLayout linedFlowLayout)
        {
            linedFlowLayout = KeepAlive(new LinedFlowLayout() { LineHeight = c_lineHeight });
            var repeater = new ItemsRepeater() {
                Layout = linedFlowLayout,
                ItemsSource = CreateItems(itemWidths),
                Width = repeaterWidth,
                HorizontalAlignment = HorizontalAlignment.Left,
                VerticalAlignment = VerticalAlignment.Top
            };

            _repeaters.Add(repeater);
            Content = repeater;
            return repeater;
        }

        private static ObservableCollection<UIElement> CreateItems(IEnumerable<double> widths)
        {
            return new ObservableCollection<UIElement>(widths.Select(w => CreateItem(w)));
        }

        private static UIElement CreateItem(double width)
        {
            return new Border() { Width = width, Height = c_lineHeight };
        }

        // LinedFlowLayout may schedule additional asynchronous measure passes while its
        // aspect ratio weights converge; let those run before validating positions.
        private void SettleLayout()
        {
            for (int pass = 0; pass < 3; pass++)
            {
                RunOnUIThread.Execute(() => Content.UpdateLayout());
                IdleSynchronizer.Wait();
            }
        }

        // Settles the layout until the condition, evaluated on the UI thread, is met. Gives up after a few rounds and leaves
        // the validation to the caller.
        private void SettleLayoutUntil(Func<bool> condition)
        {
            bool isMet = false;

            for (int round = 0; round < 5 && !isMet; round++)
            {
                SettleLayout();
                RunOnUIThread.Execute(() => isMet = condition());
            }
        }

        // Returns the position the layout arranged the item at. The layout slot is used rather than the rendered position
        // because LinedFlowLayout's default item transitions may still be animating an item into place when system
        // animations are enabled.
        private static Point GetOffset(UIElement element, UIElement relativeTo)
        {
            Verify.AreSame(relativeTo, Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(element), "Items are arranged by the repeater.");
            var slot = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot((FrameworkElement)element);
            return new Point(slot.X, slot.Y);
        }

        private static void VerifyThrowsWithHResult(int expectedHResult, Action action, string context)
        {
            Exception caught = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                caught = e;
            }

            Verify.IsNotNull(caught, context + " must throw.");
            Log.Comment($"{context}: {caught.GetType().Name} HResult=0x{caught.HResult:X8} '{caught.Message}'");
            Verify.AreEqual(expectedHResult, caught.HResult, context + " HResult");
        }
    }
}
