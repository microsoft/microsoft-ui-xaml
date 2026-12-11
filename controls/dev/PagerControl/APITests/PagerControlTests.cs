// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;
using Microsoft.UI.Xaml.Controls;
using System.Collections.Generic;
using Windows.Foundation.Collections;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{

    [TestClass]
    public class PagerControlTests : ApiTestBase
    {

        [TestMethod]
        public void VerifyAutomationPeerBehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                var pagerControl = new PagerControl();
                pagerControl.NumberOfPages = 5;
                Content = pagerControl;

                var peer = PagerControlAutomationPeer.CreatePeerForElement(pagerControl);
                var selectionPeer = peer as ISelectionProvider;
                Verify.AreEqual(false, selectionPeer.CanSelectMultiple);
                Verify.AreEqual(true, selectionPeer.IsSelectionRequired);
                Verify.AreEqual(AutomationLandmarkType.Navigation, peer.GetLandmarkType());
            });
        }

        [TestMethod]
        public void VerifyNumberPanelButtonUIABehavior()
        {
            RunOnUIThread.Execute(()=>{
                var pagerControl = new PagerControl();
                pagerControl.NumberOfPages = 5;
                pagerControl.DisplayMode = PagerControlDisplayMode.ButtonPanel;
                Content = pagerControl;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rootGrid = VisualTreeHelper.GetChild(Content, 0) as Grid;
                var repeater = VisualTreeHelper.GetChild(rootGrid, 2) as ItemsRepeater;

                for(int i=0;i<5;i++)
                {
                    var button = repeater.TryGetElement(i);
                    Verify.IsNotNull(button);
                    Verify.AreEqual(i + 1, button.GetValue(AutomationProperties.PositionInSetProperty));
                    Verify.AreEqual(5, button.GetValue(AutomationProperties.SizeOfSetProperty));
                }
            });
        }

        [TestMethod]
        public void VerifyNumberPanelRebuiltOncePerPageChange()
        {
            VerifyPageChanges(5, true, new[] { 1, 4, 0 },
                new[] { 1, 2, 3, 4, 5 },
                new[] { 1, 2, 3, 4, 5 },
                new[] { 1, 2, 3, 4, 5 });
            VerifyPageChanges(8, true, new[] { 1, 4, 7 },
                new[] { 1, 2, 3, 4, 5, 0, 8 },
                new[] { 1, 0, 4, 5, 6, 7, 8 },
                new[] { 1, 0, 4, 5, 6, 7, 8 });
            VerifyPageChanges(100, true, new[] { 1, 4, 50, 96, 99, 0 },
                new[] { 1, 2, 3, 4, 5, 0, 100 },
                new[] { 1, 0, 4, 5, 6, 0, 100 },
                new[] { 1, 0, 50, 51, 52, 0, 100 },
                new[] { 1, 0, 96, 97, 98, 99, 100 },
                new[] { 1, 0, 96, 97, 98, 99, 100 },
                new[] { 1, 2, 3, 4, 5, 0, 100 });
            VerifyPageChanges(100, false, new[] { 1, 4, 50, 99, 0 },
                new[] { 1, 2, 3, 4, 5 },
                new[] { 4, 5, 6 },
                new[] { 50, 51, 52 },
                new[] { 96, 97, 98, 99, 100 },
                new[] { 1, 2, 3, 4, 5 });
            VerifyPageChanges(-1, true, new[] { 1, 3, 20, 0 },
                new[] { 1, 2, 3, 4, 5 },
                new[] { 1, 0, 3, 4, 5 },
                new[] { 1, 0, 20, 21, 22 },
                new[] { 1, 2, 3, 4, 5 });

            void VerifyPageChanges(int pages, bool showFirstLast, int[] indices, params int[][] expectedItems)
            {
                PagerControl pager = null;
                RunOnUIThread.Execute(() =>
                {
                    pager = new PagerControl
                    {
                        NumberOfPages = pages,
                        DisplayMode = PagerControlDisplayMode.ButtonPanel,
                        ButtonPanelAlwaysShowFirstLastPageIndex = showFirstLast
                    };
                    Content = pager;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var items = (IObservableVector<object>)pager.TemplateSettings.NumberPanelItems;
                    var changes = new List<CollectionChange>();
                    int selectionEvents = 0;
                    int previousIndex = -1;
                    int newIndex = -1;
                    VectorChangedEventHandler<object> onChanged = (sender, args) => changes.Add(args.CollectionChange);
                    items.VectorChanged += onChanged;
                    pager.SelectedIndexChanged += OnSelectedIndexChanged;
                    try
                    {
                        for (int step = 0; step < indices.Length; step++)
                        {
                            changes.Clear();
                            selectionEvents = 0;
                            int oldIndex = pager.SelectedPageIndex;
                            pager.SelectedPageIndex = indices[step];

                            Verify.AreEqual(1, selectionEvents, "One selection event per page change.");
                            Verify.AreEqual(oldIndex, previousIndex);
                            Verify.AreEqual(indices[step], newIndex);
                            Verify.AreEqual(expectedItems[step].Length + 1, changes.Count, "One reset and one insertion per item.");
                            Verify.AreEqual(CollectionChange.Reset, changes[0]);
                            Verify.AreEqual(expectedItems[step].Length, items.Count);
                            for (int i = 0; i < items.Count; i++)
                            {
                                Verify.AreEqual(CollectionChange.ItemInserted, changes[i + 1]);
                                int page = expectedItems[step][i];
                                if (page == 0)
                                {
                                    Verify.AreEqual(Symbol.More, ((SymbolIcon)items[i]).Symbol);
                                }
                                else
                                {
                                    var button = (Button)items[i];
                                    Verify.AreEqual(page, (int)button.Content);
                                    Verify.AreEqual(page, AutomationProperties.GetPositionInSet(button));
                                    Verify.AreEqual(Math.Max(0, pages), AutomationProperties.GetSizeOfSet(button));
                                }
                            }
                        }
                    }
                    finally
                    {
                        items.VectorChanged -= onChanged;
                        pager.SelectedIndexChanged -= OnSelectedIndexChanged;
                    }

                    void OnSelectedIndexChanged(PagerControl sender, PagerControlSelectedIndexChangedEventArgs args)
                    {
                        selectionEvents++;
                        previousIndex = args.PreviousPageIndex;
                        newIndex = args.NewPageIndex;
                    }
                });
            }
        }

        [TestMethod]
        public void VerifyNumberPanelSelectionRedirectDuringReset()
        {
            foreach (int redirectMode in new[] { 1, 2, 3 })
            {
                PagerControl pager = null;
                RunOnUIThread.Execute(() =>
                {
                    pager = new PagerControl
                    {
                        NumberOfPages = 100,
                        DisplayMode = PagerControlDisplayMode.ButtonPanel
                    };
                    Content = pager;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var items = (IObservableVector<object>)pager.TemplateSettings.NumberPanelItems;
                    var notifications = new List<string>();
                    bool redirected = false;
                    VectorChangedEventHandler<object> onChanged = (sender, args) =>
                    {
                        string item = "-";
                        if (args.CollectionChange == CollectionChange.ItemInserted)
                        {
                            item = items[(int)args.Index] is Button button ? button.Content.ToString() : "More";
                        }
                        notifications.Add($"{args.CollectionChange}:{args.Index}:{items.Count}:{pager.SelectedPageIndex}:{item}");
                        if (!redirected && args.CollectionChange == CollectionChange.Reset)
                        {
                            redirected = true;
                            if (redirectMode == 2)
                            {
                                pager.NumberOfPages = 10;
                            }
                            else
                            {
                                pager.SelectedPageIndex = 50;
                                if (redirectMode == 3)
                                {
                                    pager.SelectedPageIndex = 1;
                                }
                            }
                        }
                    };
                    items.VectorChanged += onChanged;
                    try
                    {
                        pager.SelectedPageIndex = 1;
                        int expectedIndex = redirectMode == 1 ? 50 : 1;
                        int expectedPages = redirectMode == 2 ? 10 : 100;
                        int[] start = { 1, 2, 3, 4, 5, 0, 100 };
                        int[] center = { 1, 0, 50, 51, 52, 0, 100 };
                        int[] final = redirectMode == 1 ? center :
                            redirectMode == 2 ? new[] { 1, 2, 3, 4, 5, 0, 10 } : start;
                        Verify.IsTrue(redirected);
                        Verify.AreEqual(expectedIndex, pager.SelectedPageIndex);
                        Verify.AreEqual(expectedPages, pager.NumberOfPages);
                        Verify.AreEqual(final.Length, items.Count, "A re-entrant update must not leave stale outer buttons.");
                        for (int i = 0; i < final.Length; i++)
                        {
                            if (final[i] == 0)
                            {
                                Verify.AreEqual(Symbol.More, ((SymbolIcon)items[i]).Symbol);
                            }
                            else
                            {
                                var button = (Button)items[i];
                                Verify.AreEqual(final[i], (int)button.Content);
                                Verify.AreEqual(final[i], AutomationProperties.GetPositionInSet(button));
                                Verify.AreEqual(expectedPages, AutomationProperties.GetSizeOfSet(button));
                            }
                        }

                        var expected = new List<string>();
                        AddReset(1);
                        if (redirectMode == 2)
                        {
                            AddReset(1);
                            AddInsertions(1, 0, final);
                        }
                        else
                        {
                            AddReset(50);
                            AddInsertions(50, 0, center);
                            AddReset(50);
                            AddInsertions(50, 0, center);
                            if (redirectMode == 3)
                            {
                                AddReset(1);
                                AddInsertions(1, 0, start);
                                AddReset(1);
                                AddInsertions(1, 0, start);
                            }
                        }
                        AddInsertions(expectedIndex, 7, start);
                        AddReset(expectedIndex);
                        AddInsertions(expectedIndex, 0, final);
                        Verify.AreEqual(expected.Count, notifications.Count, "Re-entrant notification count must match the original behavior.");
                        for (int i = 0; i < expected.Count; i++)
                        {
                            Verify.AreEqual(expected[i], notifications[i], $"Notification {i}, redirect mode {redirectMode}.");
                        }

                        var root = (Grid)VisualTreeHelper.GetChild(pager, 0);
                        var repeater = (ItemsRepeater)root.Children[2];
                        var indicator = (FrameworkElement)root.Children[3];
                        var selectedButton = (FrameworkElement)items[Array.IndexOf(final, expectedIndex + 1)];
                        var bounds = selectedButton.TransformToVisual(repeater).TransformBounds(
                            new global::Windows.Foundation.Rect(0, 0, (float)repeater.ActualWidth, (float)repeater.ActualHeight));
                        Verify.AreEqual((double)bounds.X, indicator.Margin.Left);
                        Verify.AreEqual(selectedButton.ActualWidth, indicator.Width);

                        void AddReset(int selectedIndex)
                        {
                            expected.Add($"Reset:0:0:{selectedIndex}:-");
                        }

                        void AddInsertions(int selectedIndex, int offset, int[] pages)
                        {
                            for (int i = 0; i < pages.Length; i++)
                            {
                                string item = pages[i] == 0 ? "More" : pages[i].ToString();
                                expected.Add($"ItemInserted:{offset + i}:{offset + i + 1}:{selectedIndex}:{item}");
                            }
                        }
                    }
                    finally
                    {
                        items.VectorChanged -= onChanged;
                    }
                });
            }
        }

        [TestMethod]
        public void VerifyComboBoxItemsListNormal()
        {
            PagerControl control = null;
            RunOnUIThread.Execute(() =>
            {
                control = new PagerControl();
                control.NumberOfPages = 5;
                control.DisplayMode = PagerControlDisplayMode.ComboBox;
                Content = control;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(control.NumberOfPages, control.TemplateSettings.Pages.Count);
                for(int i=0;i<control.NumberOfPages;i++)
                {
                    Verify.AreEqual(i + 1, control.TemplateSettings.Pages[i]);
                }
                control.NumberOfPages = 100;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(control.NumberOfPages, control.TemplateSettings.Pages.Count);
                for (int i = 0; i < control.NumberOfPages; i++)
                {
                    Verify.AreEqual(i + 1, control.TemplateSettings.Pages[i]);
                }
            });
        }

        [TestMethod]
        public void VerifyComboBoxItemsInfiniteItems()
        {
            PagerControl control = null;
            RunOnUIThread.Execute(() =>
            {
                control = new PagerControl();
                control.NumberOfPages = 5;
                control.DisplayMode = PagerControlDisplayMode.ComboBox;
                Content = control;
                control.NumberOfPages = -1;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(100, control.TemplateSettings.Pages.Count);
                for (int i = 0; i < 100; i++)
                {
                    Verify.AreEqual(i + 1, control.TemplateSettings.Pages[i]);
                }
                control.NumberOfPages = 200;
                control.UpdateLayout();
                control.NumberOfPages = -1;
            });
            
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(200, control.TemplateSettings.Pages.Count);
                for (int i = 0; i < 200; i++)
                {
                    Verify.AreEqual(i + 1, control.TemplateSettings.Pages[i]);
                }
            });
        }

        [TestMethod]
        public void VerifyEmptyPagerDoesNotCrash()
        {
            RunOnUIThread.Execute(() =>
            {
                Content = new PagerControl();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(Content);
            });
        }

        [TestMethod]
        public void VerifySelectedIndexChangedEventArgs()
        {
            PagerControl pager = null;
            var previousIndex = -2;
            var newIndex = -2;
            RunOnUIThread.Execute(() =>
            {
                pager = new PagerControl();
                pager.SelectedIndexChanged += Pager_SelectedIndexChanged;
                Content = pager;

            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifySelectionChanged(-1, 0);

                pager.NumberOfPages = 10;
                VerifySelectionChanged(-1, 0);

                pager.SelectedPageIndex = 9;
                VerifySelectionChanged(0, 9);

                pager.SelectedPageIndex = 4;
                VerifySelectionChanged(9, 4);
            });

            void Pager_SelectedIndexChanged(PagerControl sender, PagerControlSelectedIndexChangedEventArgs args)
            {
                previousIndex = args.PreviousPageIndex;
                newIndex = args.NewPageIndex;
            }

            void VerifySelectionChanged(int expectedPreviousIndex, int expectedNewIndex)
            {
                Verify.AreEqual(expectedPreviousIndex, previousIndex, "Expected PreviousPageIndex:" + expectedPreviousIndex + ", actual: " + previousIndex);
                Verify.AreEqual(expectedNewIndex, newIndex, "Expected PreviousPageIndex:" + expectedNewIndex + ", actual: " + newIndex);
            }
        }
    }
}
