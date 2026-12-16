// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Automation;
using Windows.Foundation;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class PipsPagerTests : ApiTestBase
    {
        [TestMethod]
        public void VerifyPipSizeProbes()
        {
            RunOnUIThread.Execute(() =>
            {
                var small = new CountingPipLayout(new Size(11, 13));
                var large = new CountingPipLayout(new Size(23, 29));
                var smallStyle = small.CreateStyle();
                var largeStyle = large.CreateStyle();

                // With no pages, only the temporary pips used to size the viewport are measured.
                var pager = new PipsPager
                {
                    NumberOfPages = 0,
                    NormalPipStyle = smallStyle,
                    SelectedPipStyle = largeStyle,
                    Template = CreatePipTemplate(0)
                };
                Content = pager;
                pager.ApplyTemplate();
                var viewer = (ScrollViewer)VisualTreeHelper.GetChild(pager, 0);
                VerifyCounts(1, 1);
                Verify.AreEqual(29.0, viewer.MaxHeight);

                pager.Orientation = Orientation.Vertical;
                VerifyCounts(2, 2);
                Verify.AreEqual(23.0, viewer.MaxWidth);

                pager.SelectedPipStyle = smallStyle;
                VerifyCounts(3, 2);
                Verify.AreEqual(11.0, viewer.MaxWidth);

                pager.NormalPipStyle = largeStyle;
                VerifyCounts(3, 3);
                Verify.AreEqual(23.0, viewer.MaxWidth);

                pager.Template = CreatePipTemplate(2);
                pager.ApplyTemplate();
                viewer = (ScrollViewer)VisualTreeHelper.GetChild(pager, 0);
                VerifyCounts(4, 4);
                Verify.AreEqual(27.0, viewer.MaxWidth, "The new item template adds a margin on both sides.");

                void VerifyCounts(int smallCount, int largeCount)
                {
                    Verify.AreEqual((smallCount, largeCount), (small.MeasureCount, large.MeasureCount), "Small and large pip measurements");
                }
            });
        }

        [TestMethod]
        public void VerifyViewportSizeRequestedDuringTemplateApplication()
        {
            RunOnUIThread.Execute(() =>
            {
                var states = new SizingStateManager();
                var pager = new PipsPager
                {
                    NumberOfPages = 0,
                    NormalPipStyle = new CountingPipLayout(new Size(11, 13)).CreateStyle(),
                    SelectedPipStyle = new CountingPipLayout(new Size(23, 29)).CreateStyle(),
                    Tag = states,
                    Template = CreatePipTemplate(0)
                };
                Content = pager;
                pager.ApplyTemplate();

                Verify.AreEqual(29.0, states.HeightDuringSetup, "A sizing request before the orientation state uses the current item template.");
                Verify.AreEqual(37.0, ((ScrollViewer)VisualTreeHelper.GetChild(pager, 0)).MaxHeight, "The horizontal state selects a different item template.");

                pager.MaxVisiblePips = 5;
                pager.Template = CreatePipTemplate(2);
                pager.ApplyTemplate();
                Verify.AreEqual(33.0, states.HeightDuringSetup, "Retemplating must not publish the previous template's pip size.");
                Verify.AreEqual(37.0, ((ScrollViewer)VisualTreeHelper.GetChild(pager, 0)).MaxHeight);
            });
        }

        [TestMethod]
        public void VerifyStyleChangedWhileMeasuringPip()
        {
            RunOnUIThread.Execute(() =>
            {
                var initial = new CountingPipLayout(new Size(11, 13));
                var pager = new PipsPager
                {
                    NumberOfPages = 0,
                    NormalPipStyle = initial.CreateStyle(),
                    SelectedPipStyle = new CountingPipLayout(new Size(23, 29)).CreateStyle(),
                    Template = CreatePipTemplate(0)
                };
                initial.OnFirstMeasure = () => pager.NormalPipStyle = new CountingPipLayout(new Size(31, 41)).CreateStyle();
                Content = pager;
                pager.ApplyTemplate();
                Verify.AreEqual(41.0, ((ScrollViewer)VisualTreeHelper.GetChild(pager, 0)).MaxHeight,
                    "The initial probe must not overwrite the size measured for its replacement style.");
            });
        }

        private static ControlTemplate CreatePipTemplate(int margin) => (ControlTemplate)XamlReader.Load($@"
            <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                             xmlns:controls='using:Microsoft.UI.Xaml.Controls' TargetType='controls:PipsPager'>
                <ScrollViewer x:Name='PipsPagerScrollViewer'
                              VisualStateManager.CustomVisualStateManager='{{Binding Tag, RelativeSource={{RelativeSource TemplatedParent}}}}'>
                    <controls:ItemsRepeater x:Name='PipsPagerItemsRepeater'>
                        <controls:ItemsRepeater.ItemTemplate>
                            <DataTemplate><controls:ItemsRepeater Margin='{margin}'/></DataTemplate>
                        </controls:ItemsRepeater.ItemTemplate>
                    </controls:ItemsRepeater>
                </ScrollViewer>
            </ControlTemplate>");

        private sealed partial class SizingStateManager : VisualStateManager
        {
            public double HeightDuringSetup { get; private set; } = -1;

            protected override bool GoToStateCore(Control control, FrameworkElement templateRoot, string stateName, VisualStateGroup group, VisualState state, bool useTransitions)
            {
                var viewer = (ScrollViewer)templateRoot;
                if (stateName == "PreviousPageButtonCollapsed")
                {
                    ((PipsPager)control).MaxVisiblePips = 3;
                    HeightDuringSetup = viewer.MaxHeight;
                }
                else if (stateName == "HorizontalOrientationView")
                {
                    ((ItemsRepeater)viewer.Content).ItemTemplate = (DataTemplate)XamlReader.Load(@"
                        <DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                      xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                            <controls:ItemsRepeater Margin='4'/>
                        </DataTemplate>");
                }
                return base.GoToStateCore(control, templateRoot, stateName, group, state, useTransitions);
            }
        }

        private sealed partial class CountingPipLayout : VirtualizingLayout
        {
            private readonly Size _size;
            public int MeasureCount { get; private set; }
            public Action OnFirstMeasure { get; set; }

            public CountingPipLayout(Size size) => _size = size;

            public Style CreateStyle() => new Style(typeof(ItemsRepeater))
            {
                Setters = { new Setter(ItemsRepeater.LayoutProperty, this) }
            };

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                MeasureCount++;
                if (MeasureCount == 1)
                {
                    OnFirstMeasure?.Invoke();
                }
                return _size;
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize) => finalSize;
        }

        [TestMethod]
        public void VerifyAutomationPeerBehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                var pipsControl = new PipsPager();
                pipsControl.NumberOfPages = 5;
                Content = pipsControl;

                var peer = PipsPagerAutomationPeer.CreatePeerForElement(pipsControl);
                var selectionPeer = peer as ISelectionProvider;
                Verify.AreEqual(false, selectionPeer.CanSelectMultiple);
                Verify.AreEqual(true, selectionPeer.IsSelectionRequired);
            });
        }

        [TestMethod]
        public void VerifyPipsPagerButtonUIABehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                var pipsPager = new PipsPager();
                pipsPager.NumberOfPages = 5;
                Content = pipsPager;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rootPanel = VisualTreeHelper.GetChild(Content, 0) as StackPanel;
                var repeaterRootParent = VisualTreeHelper.GetChild(rootPanel, 1);
                ItemsRepeater repeater = null;
                while (repeater == null)
                {
                    var nextChild = VisualTreeHelper.GetChild(repeaterRootParent, 0);
                    repeater = nextChild as ItemsRepeater;
                    repeaterRootParent = nextChild;
                }
                for (int i = 0; i < 5; i++)
                {
                    var button = repeater.TryGetElement(i);
                    Verify.IsNotNull(button);
                    Verify.AreEqual(i + 1, button.GetValue(AutomationProperties.PositionInSetProperty));
                    Verify.AreEqual(5, button.GetValue(AutomationProperties.SizeOfSetProperty));
                }
            });
        }

        [TestMethod]
        public void VerifyEmptyPagerDoesNotCrash()
        {
            RunOnUIThread.Execute(() =>
            {
                Content = new PipsPager();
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
            PipsPager pager = null;
            var newIndex = -2;
            RunOnUIThread.Execute(() =>
            {
                pager = new PipsPager();
                pager.SelectedIndexChanged += Pager_SelectedIndexChanged;
                Content = pager;

            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifySelectionChanged(0);

                pager.NumberOfPages = 10;
                VerifySelectionChanged(0);

                pager.SelectedPageIndex = 9;
                VerifySelectionChanged(9);

                pager.SelectedPageIndex = 4;
                VerifySelectionChanged(4);
            });

            void Pager_SelectedIndexChanged(PipsPager sender, PipsPagerSelectedIndexChangedEventArgs args)
            {
                newIndex = sender.SelectedPageIndex;
            }

            void VerifySelectionChanged(int expectedNewIndex)
            {
                Verify.AreEqual(expectedNewIndex, newIndex, "Expected PreviousPageIndex:" + expectedNewIndex + ", actual: " + newIndex);
            }
        }
    }
}
