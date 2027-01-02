// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;

using System;
using System.Numerics;
using System.Threading;

using Windows.Foundation;
using Windows.UI;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class TwoPaneViewTests : ApiTestBase
    {
        private const double c_defaultMinWideModeWidth = 641.0;
        private const double c_defaultMinTallModeHeight = 641.0;

        [TestMethod]
        [Description("Verifies that a new template shows the panes in the places that the size of the TwoPaneView needs.")]
        public void VerifyNewTemplateShowsPanesForSize()
        {
            // There is room for one pane, for one above the other, and for both side by side.
            VerifyPanesInNewTemplate(200, 200, "[Pane2 0,0 200x200]");
            VerifyPanesInNewTemplate(200, 400, "[Pane1 0,0 200x80][Pane2 0,80 200x320]");
            VerifyPanesInNewTemplate(400, 200, "[Pane1 320,0 80x200][Pane2 0,0 320x200]");
            VerifyPanesInNewTemplate(200, 200, "[Pane2 0,0 200x200]", startFromDefaultTemplate: true);
        }

        [TestMethod]
        [Description("Verifies that a TwoPaneView that gets a new template while it isn't on the page shows its panes in the right places when it's back.")]
        public void VerifyNewTemplateSetWhileUnloadedShowsPanesForSize()
        {
            VerifyPanesInNewTemplate(400, 200, "[Pane1 320,0 80x200][Pane2 0,0 320x200]", setWhileUnloaded: true);
        }

        [TestMethod]
        [Description("Verifies that a new template without rows is used as it is, and not together with the rows of the old one.")]
        public void VerifyNewTemplateWithoutRowsShowsPane()
        {
            VerifyPanesInNewTemplate(200, 200, "[Pane2 0,0 200x200]", hasRows: false);

            // A Width property-changed callback during UpdateRowsColumns can swap to a rowless template mid-pass.
            TwoPaneView twoPaneView = null;
            bool swapped = false;
            RunOnUIThread.Execute(() =>
            {
                twoPaneView = new TwoPaneView()
                {
                    Width = 200,
                    Height = 200,
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300,
                    PanePriority = TwoPaneViewPriority.Pane2,
                    WideModeConfiguration = TwoPaneViewWideModeConfiguration.LeftRight,
                    Pane1Length = new GridLength(80),
                    Pane1 = new Border(),
                    Pane2 = new Border(),
                    Template = LoadTemplate(hasRows: true)
                };
                Content = twoPaneView;
                Content.UpdateLayout();

                var grid = VisualTreeHelper.GetChild(twoPaneView, 0) as Grid;
                Verify.IsNotNull(grid);
                grid.ColumnDefinitions[0].RegisterPropertyChangedCallback(ColumnDefinition.WidthProperty, (sender, dp) =>
                {
                    if (!swapped)
                    {
                        swapped = true;
                        // Raise MinWideModeWidth so the nested UpdateMode chooses SinglePane, while the outer
                        // UpdateMode had computed LeftRight. If UpdateMode doesn't bail out, it clobbers Mode to Wide.
                        twoPaneView.MinWideModeWidth = 500;
                        twoPaneView.Template = LoadTemplate(hasRows: false);
                        twoPaneView.ApplyTemplate();
                    }
                });
                twoPaneView.Width = 400;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(swapped, "The Width callback should have applied the rowless template during UpdateRowsColumns.");
                Verify.AreEqual(TwoPaneViewMode.SinglePane, twoPaneView.Mode, "Outer UpdateMode must not clobber the mode computed by the replacement template.");
                Verify.AreEqual("[Pane2 0,0 400x200]", GetShownPanes(twoPaneView), "The replacement template should keep SinglePane layout.");
            });
        }

        [TestMethod]
        [Description("Verifies that a pane hidden when a new template is applied still sizes its content to the pane when the TwoPaneView gets wider.")]
        public void VerifyHiddenPaneAfterNewTemplateSizesContentWhenWidened()
        {
            TwoPaneView twoPaneView = null;
            Grid pane1 = null;

            RunOnUIThread.Execute(() =>
            {
                pane1 = new Grid();
                pane1.RowDefinitions.Add(new RowDefinition() { Height = new GridLength(1, GridUnitType.Star) });
                pane1.Children.Add(new Border() { Height = 300 });

                twoPaneView = new TwoPaneView()
                {
                    Width = 200,
                    Height = 200,
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300,
                    PanePriority = TwoPaneViewPriority.Pane2,
                    WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft,
                    Pane1Length = new GridLength(80),
                    Pane1 = pane1,
                    Pane2 = new Border(),
                    Template = LoadTemplate(hasRows: true)
                };
                Content = twoPaneView;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("[Pane2 0,0 200x200]", GetShownPanes(twoPaneView), "Pane1 is hidden before the new template.");
                twoPaneView.Template = LoadTemplate(hasRows: true);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("[Pane2 0,0 200x200]", GetShownPanes(twoPaneView), "Pane1 stays hidden after the new template.");
                twoPaneView.Width = 400;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var pane1ScrollViewer = twoPaneView.FindVisualChildByName("PART_Pane1ScrollViewer") as ScrollViewer;
                var presenter = pane1ScrollViewer?.FindVisualChildByName("ScrollContentPresenter") as ScrollContentPresenter;
                Verify.IsNotNull(presenter, "Pane1 ScrollViewer should have a ScrollContentPresenter.");
                Verify.IsTrue(presenter.SizesContentToTemplatedParent, "Pane1 ScrollContentPresenter should size content to its templated parent.");
                Verify.AreEqual("[Pane1 320,0 80x200][Pane2 0,0 320x200]", GetShownPanes(twoPaneView),
                    "After getting wider, Pane1 should fit the TwoPaneView height instead of overflowing.");
            });
        }

        private void VerifyPanesInNewTemplate(double width, double height, string expectedPanes, bool hasRows = true, bool setWhileUnloaded = false, bool startFromDefaultTemplate = false)
        {
            TwoPaneView twoPaneView = null;
            UIElement pane1 = null;
            UIElement pane2 = null;
            int modeChangedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                pane1 = new Border() { MinWidth = 50 };
                pane2 = new Border();
                twoPaneView = new TwoPaneView()
                {
                    Width = width,
                    Height = height,
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300,
                    PanePriority = TwoPaneViewPriority.Pane2,
                    WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft,
                    Pane1Length = new GridLength(80),
                    Pane1 = pane1,
                    Pane2 = pane2
                };
                if (!startFromDefaultTemplate)
                {
                    twoPaneView.Template = LoadTemplate(hasRows: true);
                }
                Content = twoPaneView;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedPanes, GetShownPanes(twoPaneView), "The first template shows the panes.");
                twoPaneView.ModeChanged += (sender, args) => modeChangedCount++;

                if (startFromDefaultTemplate)
                {
                    // The shipped default template hosts panes in Border.Child; detach them before swapping templates.
                    if (VisualTreeHelper.GetParent(pane1) is Border pane1Host) { pane1Host.Child = null; }
                    if (VisualTreeHelper.GetParent(pane2) is Border pane2Host) { pane2Host.Child = null; }
                    twoPaneView.Pane1 = null;
                    twoPaneView.Pane2 = null;
                }

                if (setWhileUnloaded)
                {
                    Content = null;
                }
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                twoPaneView.Template = LoadTemplate(hasRows);

                if (setWhileUnloaded)
                {
                    Content = twoPaneView;
                }
            });

            IdleSynchronizer.Wait();

            if (startFromDefaultTemplate)
            {
                RunOnUIThread.Execute(() =>
                {
                    twoPaneView.Pane1 = pane1;
                    twoPaneView.Pane2 = pane2;
                });

                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedPanes, GetShownPanes(twoPaneView), "The new template should show the panes in the same places.");
                Verify.AreEqual(0, modeChangedCount, "ModeChanged should not be raised, because the mode is the same.");
            });
        }

        // The panes that are on the page, each with its place and its size.
        private static string GetShownPanes(TwoPaneView twoPaneView)
        {
            return Describe("Pane1", (FrameworkElement)twoPaneView.Pane1) + Describe("Pane2", (FrameworkElement)twoPaneView.Pane2);

            string Describe(string name, FrameworkElement pane)
            {
                DependencyObject element = pane;
                while (element is UIElement uiElement && !ReferenceEquals(element, twoPaneView) && uiElement.Visibility == Visibility.Visible)
                {
                    element = VisualTreeHelper.GetParent(element);
                }

                if (!ReferenceEquals(element, twoPaneView))
                {
                    return "";
                }

                var place = pane.TransformToVisual(twoPaneView).TransformPoint(new Point(0, 0));
                return $"[{name} {place.X},{place.Y} {pane.ActualWidth}x{pane.ActualHeight}]";
            }
        }

        // Like the default template, but with a ContentPresenter around each pane, because the next template can take a pane from there.
        // Without rows, the second pane stays in its own column, which has all the width when the first pane is hidden.
        private static ControlTemplate LoadTemplate(bool hasRows)
        {
            const string rows =
                    @"<Grid.RowDefinitions>
                        <RowDefinition x:Name='PART_RowTop' Height='*'/>
                        <RowDefinition x:Name='PART_RowMiddle' Height='0'/>
                        <RowDefinition x:Name='PART_RowBottom' Height='0'/>
                      </Grid.RowDefinitions>";

            return (ControlTemplate)XamlReader.Load(
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                   xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                   TargetType='controls:TwoPaneView'>
                    <Grid>
                      <VisualStateManager.VisualStateGroups>
                        <VisualStateGroup x:Name='ModeStates'>
                          <VisualState x:Name='ViewMode_RightLeft'>
                            <VisualState.Setters>
                              <Setter Target='PART_Pane1ScrollViewer.(Grid.Column)' Value='2'/>
                              <Setter Target='PART_Pane2ScrollViewer.(Grid.Column)' Value='0'/>
                            </VisualState.Setters>
                          </VisualState>
                          <VisualState x:Name='ViewMode_TopBottom'>
                            <VisualState.Setters>
                              <Setter Target='PART_Pane2ScrollViewer.(Grid.Column)' Value='0'/>
                              <Setter Target='PART_Pane2ScrollViewer.(Grid.Row)' Value='2'/>
                            </VisualState.Setters>
                          </VisualState>
                          <VisualState x:Name='ViewMode_TwoOnly'>
                            <VisualState.Setters>
                              <Setter Target='PART_Pane1ScrollViewer.Visibility' Value='Collapsed'/>" +
                              (hasRows ? "<Setter Target='PART_Pane2ScrollViewer.(Grid.Column)' Value='0'/>" : "") +
                          @"</VisualState.Setters>
                          </VisualState>
                        </VisualStateGroup>
                      </VisualStateManager.VisualStateGroups>
                      <Grid.ColumnDefinitions>
                        <ColumnDefinition x:Name='PART_ColumnLeft' Width='Auto'/>
                        <ColumnDefinition x:Name='PART_ColumnMiddle' Width='0'/>
                        <ColumnDefinition x:Name='PART_ColumnRight' Width='*'/>
                      </Grid.ColumnDefinitions>" +
                      (hasRows ? rows : "") +
                    @"<ScrollViewer x:Name='PART_Pane1ScrollViewer'>
                        <ContentPresenter Content='{TemplateBinding Pane1}'/>
                      </ScrollViewer>
                      <ScrollViewer x:Name='PART_Pane2ScrollViewer' Grid.Column='2'>
                        <ContentPresenter Content='{TemplateBinding Pane2}'/>
                      </ScrollViewer>
                    </Grid>
                  </ControlTemplate>");
        }

        [TestMethod]
        [Description("Verifies the TwoPaneView default properties.")]
        public void VerifyDefaultsAndBasicSetting()
        {
            TwoPaneView twoPaneView = null;
            UIElement pane1 = null;
            UIElement pane2 = null;

            RunOnUIThread.Execute(() =>
            {
                pane1 = new Grid();
                pane2 = new Grid();

                twoPaneView = new TwoPaneView();
                Verify.IsNotNull(twoPaneView);

                // Verify Defaults
                Verify.IsNull(twoPaneView.Pane1);
                Verify.IsNull(twoPaneView.Pane2);
                Verify.AreEqual(TwoPaneViewPriority.Pane1, twoPaneView.PanePriority);
                Verify.AreEqual(TwoPaneViewMode.SinglePane, twoPaneView.Mode);
                Verify.AreEqual(TwoPaneViewWideModeConfiguration.LeftRight, twoPaneView.WideModeConfiguration);
                Verify.AreEqual(TwoPaneViewTallModeConfiguration.TopBottom, twoPaneView.TallModeConfiguration);
                Verify.AreEqual(c_defaultMinWideModeWidth, twoPaneView.MinWideModeWidth);
                Verify.AreEqual(c_defaultMinTallModeHeight, twoPaneView.MinTallModeHeight);

                // Verify basic setters
                twoPaneView.Pane1 = pane1;
                twoPaneView.Pane2 = pane2;
                twoPaneView.PanePriority = TwoPaneViewPriority.Pane2;
                twoPaneView.WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft;
                twoPaneView.TallModeConfiguration = TwoPaneViewTallModeConfiguration.BottomTop;
                twoPaneView.MinWideModeWidth = 500;
                twoPaneView.MinTallModeHeight = 700;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(pane1, twoPaneView.Pane1);
                Verify.AreEqual(pane2, twoPaneView.Pane2);
                Verify.AreEqual(TwoPaneViewPriority.Pane2, twoPaneView.PanePriority);
                Verify.AreEqual(TwoPaneViewWideModeConfiguration.RightLeft, twoPaneView.WideModeConfiguration);
                Verify.AreEqual(TwoPaneViewTallModeConfiguration.BottomTop, twoPaneView.TallModeConfiguration);
                Verify.AreEqual(500, twoPaneView.MinWideModeWidth);
                Verify.AreEqual(700, twoPaneView.MinTallModeHeight);

                // Verify nullable values
                twoPaneView.Pane1 = null;
                twoPaneView.Pane2 = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(twoPaneView.Pane1);
                Verify.IsNull(twoPaneView.Pane2);
            });
        }
    }
}
