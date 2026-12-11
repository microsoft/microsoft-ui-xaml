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

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public class LinedFlowLayoutTests : ApiTestBase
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
