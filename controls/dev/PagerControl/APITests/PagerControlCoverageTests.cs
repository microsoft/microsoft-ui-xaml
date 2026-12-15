// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Windows.Input;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using PagerControlSelectedIndexChangedHandler = global::System.EventHandler<PagerControl, PagerControlSelectedIndexChangedEventArgs>;
#else
    using PagerControlSelectedIndexChangedHandler = global::Windows.Foundation.TypedEventHandler<PagerControl, PagerControlSelectedIndexChangedEventArgs>;
#endif

    // PagerControl behaviors that need no real input: the button panel with and without first/last page buttons,
    // the edge button commands, selection clamping, the Auto display mode and the automation peer's Selection pattern.
    [TestClass]
    public class PagerControlCoverageTests : ApiTestBase
    {
        private const string Ellipsis = "...";

        // Runs a step on the UI thread. An exception thrown by the step (for example after a failed null check)
        // is reported as a test failure on the test thread instead of escaping on the UI thread and taking down
        // the test host.
        private static void RunOnUI(Action action)
        {
            Exception error = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    error = e;
                }
            });
            if (error != null)
            {
                Verify.Fail("Unexpected exception on the UI thread: " + error);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Toggling ButtonPanelAlwaysShowFirstLastPageIndex after the template is applied rebuilds the button panel around the selected page (with or without first/last page and ellipses) and keeps the selection indicator under the selected page.")]
        public void VerifyAlwaysShowFirstLastToggleRebuildsNumberPanel()
        {
            PagerControl pager = null;

            RunOnUI(() =>
            {
                pager = new PagerControl
                {
                    DisplayMode = PagerControlDisplayMode.ButtonPanel,
                    NumberOfPages = 20,
                    SelectedPageIndex = 10,
                };
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                // The indicator is only checked after changes made once the control is laid out.
                Verify.AreEqual("1,...,10,11,12,...,20", DescribeNumberPanel(pager), "Initial panel with first and last page");

                pager.ButtonPanelAlwaysShowFirstLastPageIndex = false;
                Content.UpdateLayout();
                Verify.AreEqual("10,11,12", DescribeNumberPanel(pager), "Without first/last page only the neighbours of the selected page remain.");
                VerifyIndicatorUnderPage(pager, 11);
                Verify.AreEqual(10, pager.SelectedPageIndex, "The selection does not change.");

                pager.ButtonPanelAlwaysShowFirstLastPageIndex = true;
                Content.UpdateLayout();
                Verify.AreEqual("1,...,10,11,12,...,20", DescribeNumberPanel(pager), "Showing first/last page again restores the full panel.");
                VerifyIndicatorUnderPage(pager, 11);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Without first/last page buttons, the button panel shows the first five, the selected page with its neighbours, or the last five pages at the start/center/end boundaries, and the indicator is always under the selected page.")]
        public void VerifyNumberPanelIndicatorTracksSelectionWithoutFirstLast()
        {
            PagerControl pager = null;

            RunOnUI(() =>
            {
                pager = new PagerControl
                {
                    DisplayMode = PagerControlDisplayMode.ButtonPanel,
                    NumberOfPages = 20,
                    ButtonPanelAlwaysShowFirstLastPageIndex = false,
                };
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual("1,2,3,4,5", DescribeNumberPanel(pager), "First page selected");
                SelectAndVerifyPanel(pager, 2, "1,2,3,4,5", "Page 3");

                SelectAndVerifyPanel(pager, 3, "1,2,3,4,5", "Last index of the start range (page 4)");
                SelectAndVerifyPanel(pager, 4, "4,5,6", "First index of the center range (page 5)");
                SelectAndVerifyPanel(pager, 15, "15,16,17", "Last index of the center range (page 16)");
                SelectAndVerifyPanel(pager, 16, "16,17,18,19,20", "First index of the end range (page 17)");
                SelectAndVerifyPanel(pager, 18, "16,17,18,19,20", "Page 19");
                SelectAndVerifyPanel(pager, 19, "16,17,18,19,20", "Last page");

                pager.ButtonPanelAlwaysShowFirstLastPageIndex = true;
                Content.UpdateLayout();
                Verify.AreEqual("1,...,16,17,18,19,20", DescribeNumberPanel(pager), "End range with first page");
                VerifyIndicatorUnderPage(pager, 20);

                SelectAndVerifyPanel(pager, 16, "1,...,16,17,18,19,20", "First index of the end range with first page");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Invoking the first/previous/next/last page buttons changes the page and executes only the matching command, once, with a null parameter.")]
        public void VerifyEdgeButtonCommandsExecute()
        {
            PagerControl pager = null;
            var first = new RecordingCommand();
            var previous = new RecordingCommand();
            var next = new RecordingCommand();
            var last = new RecordingCommand();
            var events = new List<Tuple<int, int>>();
            int totalEvents = 0;
            PagerControlSelectedIndexChangedHandler handler = (sender, args) => events.Add(Tuple.Create(args.PreviousPageIndex, args.NewPageIndex));

            RunOnUI(() =>
            {
                pager = new PagerControl
                {
                    DisplayMode = PagerControlDisplayMode.ComboBox,
                    NumberOfPages = 10,
                    FirstButtonCommand = first,
                    PreviousButtonCommand = previous,
                    NextButtonCommand = next,
                    LastButtonCommand = last,
                };
                Content = pager;
                Content.UpdateLayout();
                pager.SelectedPageIndex = 5;
                pager.SelectedIndexChanged += handler;
            });

            IdleSynchronizer.Wait();

            try
            {
                InvokeEdgeButton(pager, "FirstPageButton", 0, Tuple.Create(5, 0));
                VerifyCommands(first, 1, previous, 0, next, 0, last, 0, "after First");
                RunOnUI(() =>
                {
                    Verify.IsFalse(GetPart<Button>(pager, "FirstPageButton").IsEnabled, "On the first page the first page button is disabled.");
                    Verify.IsFalse(GetPart<Button>(pager, "PreviousPageButton").IsEnabled, "On the first page the previous page button is disabled.");
                });

                InvokeEdgeButton(pager, "NextPageButton", 1, Tuple.Create(0, 1));
                VerifyCommands(first, 1, previous, 0, next, 1, last, 0, "after Next");

                InvokeEdgeButton(pager, "LastPageButton", 9, Tuple.Create(1, 9));
                VerifyCommands(first, 1, previous, 0, next, 1, last, 1, "after Last");
                RunOnUI(() =>
                {
                    Verify.IsFalse(GetPart<Button>(pager, "NextPageButton").IsEnabled, "On the last page the next page button is disabled.");
                });

                InvokeEdgeButton(pager, "PreviousPageButton", 8, Tuple.Create(9, 8));
                VerifyCommands(first, 1, previous, 1, next, 1, last, 1, "after Previous");

                foreach (var command in new[] { first, previous, next, last })
                {
                    Verify.IsTrue(command.Parameters.All(p => p == null), "Edge button commands are executed with a null parameter.");
                }
                Verify.AreEqual(4, totalEvents, "One SelectedIndexChanged per button.");
            }
            finally
            {
                RunOnUI(() => pager.SelectedIndexChanged -= handler);
            }

            void InvokeEdgeButton(PagerControl control, string buttonName, int expectedPage, Tuple<int, int> expectedEvent)
            {
                RunOnUI(() =>
                {
                    events.Clear();
                    var button = GetPart<Button>(control, buttonName);
                    if (button == null)
                    {
                        Verify.Fail(buttonName + " was not found.");
                        return;
                    }
                    Verify.IsTrue(button.IsEnabled, "Precondition: " + buttonName + " is enabled.");
                    var invokeProvider = new ButtonAutomationPeer(button).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    invokeProvider.Invoke();
                });
                IdleSynchronizer.Wait();
                RunOnUI(() =>
                {
                    Verify.AreEqual(expectedPage, control.SelectedPageIndex, buttonName + ": SelectedPageIndex");
                    Verify.AreEqual(1, events.Count, buttonName + ": one SelectedIndexChanged");
                    if (events.Count == 1)
                    {
                        Verify.AreEqual(expectedEvent.Item1, events[0].Item1, buttonName + ": PreviousPageIndex");
                        Verify.AreEqual(expectedEvent.Item2, events[0].Item2, buttonName + ": NewPageIndex");
                    }
                    totalEvents += events.Count;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "SelectedPageIndex above the last page or below zero, and NumberOfPages shrinking below the selection, end on a page inside the range; every SelectedIndexChanged reports that final page.")]
        public void VerifySelectionClampedToPageRange()
        {
            PagerControl pager = null;
            var events = new List<Tuple<int, int>>();
            PagerControlSelectedIndexChangedHandler handler = (sender, args) => events.Add(Tuple.Create(args.PreviousPageIndex, args.NewPageIndex));

            RunOnUI(() =>
            {
                pager = new PagerControl { NumberOfPages = 10 };
                Content = pager;
                Content.UpdateLayout();
                pager.SelectedIndexChanged += handler;
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    events.Clear();
                    pager.SelectedPageIndex = 7;
                    Verify.AreEqual(7, pager.SelectedPageIndex, "In-range selection");
                    Verify.AreEqual(1, events.Count, "An in-range selection raises one event.");
                    if (events.Count == 1)
                    {
                        Verify.AreEqual(0, events[0].Item1, "PreviousPageIndex");
                        Verify.AreEqual(7, events[0].Item2, "NewPageIndex");
                    }

                    ClampAndVerify(pager, events, () => pager.SelectedPageIndex = 15, 7, 9, "SelectedPageIndex 15 of 10 pages");

                    pager.SelectedPageIndex = 5;
                    ClampAndVerify(pager, events, () => pager.SelectedPageIndex = 10, 5, 9, "SelectedPageIndex equal to NumberOfPages");

                    pager.SelectedPageIndex = 8;
                    events.Clear();
                    pager.SelectedPageIndex = 9;
                    Verify.AreEqual(9, pager.SelectedPageIndex, "The last page is in range.");
                    Verify.AreEqual(1, events.Count, "Selecting the last page is not clamped and raises one event.");

                    ClampAndVerify(pager, events, () => pager.SelectedPageIndex = -5, 9, 0, "Negative SelectedPageIndex");

                    pager.SelectedPageIndex = 7;
                    ClampAndVerify(pager, events, () => pager.NumberOfPages = 5, 7, 4, "NumberOfPages 5 with page 8 selected");
                    Verify.AreEqual(5, pager.TemplateSettings.Pages.Count, "Five page entries after shrinking.");

                    events.Clear();
                    pager.NumberOfPages = 8;
                    Verify.AreEqual(4, pager.SelectedPageIndex, "Growing NumberOfPages keeps the selection.");
                    Verify.AreEqual(0, events.Count, "Growing NumberOfPages does not raise SelectedIndexChanged.");
                    Verify.AreEqual(8, pager.TemplateSettings.Pages.Count, "Eight page entries after growing.");
                });
            }
            finally
            {
                RunOnUI(() => pager.SelectedIndexChanged -= handler);
            }
        }

        [TestMethod]
        [TestProperty("Description", "DisplayMode Auto shows the NumberBox for infinite pages and for 10 or more pages, and the ComboBox below 10 pages.")]
        public void VerifyAutoDisplayModeStates()
        {
            PagerControl pager = null;

            RunOnUI(() =>
            {
                pager = new PagerControl { NumberOfPages = -1 };
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual(PagerControlDisplayMode.Auto, pager.DisplayMode, "Precondition: the default display mode is Auto.");
                VerifyDisplayMode(pager, "NumberBoxVisible", "Auto with infinite pages");
                Verify.AreEqual("InfiniteItems", GetCurrentState(pager, "InfiniteItemsDisplayMode"), "Infinite pages");

                pager.NumberOfPages = 9;
                VerifyDisplayMode(pager, "ComboBoxVisible", "Auto with 9 pages");
                Verify.AreEqual("FiniteItems", GetCurrentState(pager, "InfiniteItemsDisplayMode"), "Nine pages are finite");

                pager.NumberOfPages = 10;
                VerifyDisplayMode(pager, "NumberBoxVisible", "Auto with 10 pages");

                pager.NumberOfPages = -1;
                VerifyDisplayMode(pager, "NumberBoxVisible", "Auto back to infinite pages");
                Verify.AreEqual("InfiniteItems", GetCurrentState(pager, "InfiniteItemsDisplayMode"), "Infinite pages again");

                pager.DisplayMode = PagerControlDisplayMode.ButtonPanel;
                Verify.AreEqual("NumberPanelVisible", GetCurrentState(pager, "PagerDisplayModeStates"), "ButtonPanel");
                pager.DisplayMode = PagerControlDisplayMode.Auto;
                VerifyDisplayMode(pager, "NumberBoxVisible", "Switching back to Auto with infinite pages");
            });
        }

        [TestMethod]
        [TestProperty("Description", "PagerControlAutomationPeer returns itself for the Selection pattern (single, required selection) and no Invoke/Value pattern; GetSelection can be called in every display mode and reports at most the one selected page.")]
        public void VerifyAutomationPeerSelectionPattern()
        {
            PagerControl pager = null;

            RunOnUI(() =>
            {
                pager = new PagerControl { NumberOfPages = 5, DisplayMode = PagerControlDisplayMode.ButtonPanel };
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(pager);
                Verify.IsTrue(peer is PagerControlAutomationPeer, "A PagerControl should create a PagerControlAutomationPeer.");
                var selectionProvider = peer.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                if (selectionProvider == null)
                {
                    Verify.Fail("PagerControlAutomationPeer should support the Selection pattern.");
                    return;
                }
                Verify.IsFalse(selectionProvider.CanSelectMultiple, "CanSelectMultiple");
                Verify.IsTrue(selectionProvider.IsSelectionRequired, "IsSelectionRequired");
                Verify.IsNull(peer.GetPattern(PatternInterface.Invoke), "PagerControl does not support Invoke.");
                Verify.IsNull(peer.GetPattern(PatternInterface.Value), "PagerControl does not support Value.");

                VerifySelectionIsAtMostOne(selectionProvider, "ButtonPanel");
                pager.SelectedPageIndex = 3;
                VerifySelectionIsAtMostOne(selectionProvider, "ButtonPanel after a page change");
                pager.DisplayMode = PagerControlDisplayMode.ComboBox;
                VerifySelectionIsAtMostOne(selectionProvider, "ComboBox");
                pager.DisplayMode = PagerControlDisplayMode.NumberBox;
                VerifySelectionIsAtMostOne(selectionProvider, "NumberBox");
            });
        }

        private static void ClampAndVerify(PagerControl pager, List<Tuple<int, int>> events, Action change, int pageBefore, int expectedPage, string description)
        {
            events.Clear();
            change();
            Verify.AreEqual(expectedPage, pager.SelectedPageIndex, description + ": final SelectedPageIndex");
            Verify.IsGreaterThanOrEqual(events.Count, 1, description + ": SelectedIndexChanged should be raised.");
            foreach (var e in events)
            {
                Verify.AreEqual(expectedPage, e.Item2,
                    string.Format(CultureInfo.InvariantCulture, "{0}: every event should report the final page, saw {1} -> {2}.", description, e.Item1, e.Item2));
            }
            Verify.IsTrue(events.Any(e => e.Item1 == pageBefore),
                string.Format(CultureInfo.InvariantCulture, "{0}: an event should report the page before the change ({1}) as PreviousPageIndex.", description, pageBefore));
        }

        private static void SelectAndVerifyPanel(PagerControl pager, int selectedIndex, string expectedPanel, string description)
        {
            pager.SelectedPageIndex = selectedIndex;
            pager.UpdateLayout();
            Verify.AreEqual(selectedIndex, pager.SelectedPageIndex, description + ": SelectedPageIndex");
            Verify.AreEqual(expectedPanel, DescribeNumberPanel(pager), description + ": panel");
            VerifyIndicatorUnderPage(pager, selectedIndex + 1);
        }

        // Describes the button panel as page numbers, with "..." for the ellipsis icons.
        private static string DescribeNumberPanel(PagerControl pager)
        {
            return string.Join(",", pager.TemplateSettings.NumberPanelItems.Select(item =>
            {
                if (item is Button button)
                {
                    return Convert.ToString(button.Content, CultureInfo.InvariantCulture);
                }
                if (item is SymbolIcon icon)
                {
                    return icon.Symbol == Symbol.More ? Ellipsis : "?" + icon.Symbol;
                }
                return "?" + item;
            }));
        }

        private static void VerifyIndicatorUnderPage(PagerControl pager, int page)
        {
            var repeater = GetPart<ItemsRepeater>(pager, "NumberPanelItemsRepeater");
            var indicator = GetPart<FrameworkElement>(pager, "NumberPanelCurrentPageIndicator");
            if (repeater == null || indicator == null)
            {
                Verify.Fail("The number panel template parts were not found.");
                return;
            }

            var items = pager.TemplateSettings.NumberPanelItems;
            int index = -1;
            for (int i = 0; i < items.Count; ++i)
            {
                if (items[i] is Button button && Equals(button.Content, page))
                {
                    index = i;
                }
            }
            if (index < 0)
            {
                Verify.Fail(string.Format(CultureInfo.InvariantCulture, "The panel should contain a button for page {0}.", page));
                return;
            }

            var element = repeater.TryGetElement(index) as FrameworkElement;
            if (element == null)
            {
                Verify.Fail(string.Format(CultureInfo.InvariantCulture, "The button for page {0} should be realized.", page));
                return;
            }
            double x = element.TransformToVisual(repeater).TransformPoint(new Point(0, 0)).X;
            Verify.IsTrue(Math.Abs(indicator.Margin.Left - x) <= 0.5,
                string.Format(CultureInfo.InvariantCulture, "The indicator should start at page {0} (x={1}), actual margin {2}.", page, x, indicator.Margin.Left));
            Verify.IsTrue(Math.Abs(indicator.Width - element.ActualWidth) <= 0.5,
                string.Format(CultureInfo.InvariantCulture, "The indicator should be as wide as page {0}'s button ({1}), actual {2}.", page, element.ActualWidth, indicator.Width));

            // The other buttons start elsewhere, so the margin identifies exactly one page.
            for (int i = 0; i < items.Count; ++i)
            {
                if (i != index && repeater.TryGetElement(i) is FrameworkElement other)
                {
                    double otherX = other.TransformToVisual(repeater).TransformPoint(new Point(0, 0)).X;
                    Verify.IsTrue(Math.Abs(otherX - x) > 0.5, "Precondition: panel entries have distinct positions.");
                }
            }
        }

        private static void VerifyDisplayMode(PagerControl pager, string expectedState, string description)
        {
            Verify.AreEqual(expectedState, GetCurrentState(pager, "PagerDisplayModeStates"), description + ": display mode state");
            var numberBox = GetPart<FrameworkElement>(pager, "NumberBoxDisplay");
            var comboBox = GetPart<FrameworkElement>(pager, "ComboBoxDisplay");
            Verify.AreEqual(expectedState == "NumberBoxVisible" ? Visibility.Visible : Visibility.Collapsed, numberBox.Visibility, description + ": NumberBox visibility");
            Verify.AreEqual(expectedState == "ComboBoxVisible" ? Visibility.Visible : Visibility.Collapsed, comboBox.Visibility, description + ": ComboBox visibility");
        }

        // The peer currently reports no selected element (repeater indices do not map to page indices, task.ms/61570104),
        // so only the Selection pattern contract is checked: the call succeeds and reports at most one selected page.
        private static void VerifySelectionIsAtMostOne(ISelectionProvider provider, string description)
        {
            var selection = provider.GetSelection();
            // An empty WinRT array can reach C# as null.
            int count = selection == null ? 0 : selection.Length;
            Verify.IsTrue(count <= 1, string.Format(CultureInfo.InvariantCulture,
                "{0}: a single-selection pager reports at most one selected element, got {1}.", description, count));
        }

        private static void VerifyCommands(RecordingCommand first, int firstCount, RecordingCommand previous, int previousCount,
            RecordingCommand next, int nextCount, RecordingCommand last, int lastCount, string description)
        {
            Verify.AreEqual(firstCount, first.ExecuteCount, "FirstButtonCommand executions " + description);
            Verify.AreEqual(previousCount, previous.ExecuteCount, "PreviousButtonCommand executions " + description);
            Verify.AreEqual(nextCount, next.ExecuteCount, "NextButtonCommand executions " + description);
            Verify.AreEqual(lastCount, last.ExecuteCount, "LastButtonCommand executions " + description);
        }

        // Returns the current state of a visual state group defined on the template root of a control.
        private static string GetCurrentState(Control control, string groupName)
        {
            if (VisualTreeHelper.GetChildrenCount(control) == 0)
            {
                return null;
            }
            var templateRoot = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            if (templateRoot == null)
            {
                return null;
            }
            var group = VisualStateManager.GetVisualStateGroups(templateRoot).FirstOrDefault(g => g.Name == groupName);
            return group?.CurrentState?.Name;
        }

        private static T GetPart<T>(PagerControl pager, string name) where T : class
        {
            return pager.FindVisualChildByName(name) as T;
        }

        private sealed class RecordingCommand : ICommand
        {
            public int ExecuteCount { get; private set; }
            public List<object> Parameters { get; } = new List<object>();

#pragma warning disable CS0067 // The event is required by ICommand but never raised.
            public event EventHandler CanExecuteChanged;
#pragma warning restore CS0067

            public bool CanExecute(object parameter)
            {
                return true;
            }

            public void Execute(object parameter)
            {
                ExecuteCount++;
                Parameters.Add(parameter);
            }
        }
    }
}
