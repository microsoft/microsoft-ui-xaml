// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Common;
using Microsoft.UI.Xaml.Markup;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using Microsoft.UI.Xaml.Media;
using System.Security.Cryptography.X509Certificates;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using System.Linq;
using System.Threading;
using Windows.Foundation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{

    [TestClass]
    public partial class BreadcrumbTests : ApiTestBase
    {

        [TestMethod]
        public void VerifyBreadcrumbDefaultAPIValues()
        {
            RunOnUIThread.Execute(() =>
            {
                BreadcrumbBar breadcrumb = new BreadcrumbBar();
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);

                Content = stackPanel;
                Content.UpdateLayout();

                Verify.IsNull(breadcrumb.ItemsSource, "The default ItemsSource property value must be null");
                Verify.IsNull(breadcrumb.ItemTemplate, "The default ItemTemplate property value must be null");
            });
        }

        [TestMethod]
        public void VerifyDefaultBreadcrumb()
        {
            BreadcrumbBar breadcrumb = null;
            RunOnUIThread.Execute(() =>
            {
                breadcrumb = new BreadcrumbBar();
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater could not be retrieved");

                var breadcrumbNode1 = breadcrumbItemsRepeater.TryGetElement(1);
                Verify.IsNull(breadcrumbNode1, "There should be no items.");
            });
        }

        [TestMethod]
        public void VerifyCustomItemTemplate()
        {
            BreadcrumbBar breadcrumb = null;
            BreadcrumbBar breadcrumb2 = null;
            RunOnUIThread.Execute(() =>
            {
                breadcrumb = new BreadcrumbBar();
                breadcrumb.ItemsSource = new List<string>() { "Node 1", "Node 2" };

                // Set a custom ItemTemplate to be wrapped in a BreadcrumbBarItem.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}'/>
                        </DataTemplate>");

                breadcrumb.ItemTemplate = itemTemplate;

                breadcrumb2 = new BreadcrumbBar();
                breadcrumb2.ItemsSource = new List<string>() { "Node 1", "Node 2" };

                // Set a custom ItemTemplate which is already a BreadcrumbBarItem. No wrapping should be performed.
                var itemTemplate2 = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                            <controls:BreadcrumbBarItem Foreground='Blue'>
                              <TextBlock Text = '{Binding}'/>
                            </controls:BreadcrumbBarItem>
                        </DataTemplate>");       

                breadcrumb2.ItemTemplate = itemTemplate2;

                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                stackPanel.Children.Add(breadcrumb2);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                ItemsRepeater breadcrumbItemsRepeater2 = (ItemsRepeater)breadcrumb2.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater could not be retrieved");
                Verify.IsNotNull(breadcrumbItemsRepeater2, "The underlying items repeater could not be retrieved");

                var breadcrumbNode1 = breadcrumbItemsRepeater.TryGetElement(1) as BreadcrumbBarItem;
                var breadcrumbNode2 = breadcrumbItemsRepeater2.TryGetElement(1) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode1, "Our custom ItemTemplate should have been wrapped in a BreadcrumbBarItem.");
                Verify.IsNotNull(breadcrumbNode2, "Our custom ItemTemplate should have been wrapped in a BreadcrumbBarItem.");

                // change this conditions
                bool testCondition = !(breadcrumbNode1.Foreground is SolidColorBrush brush && brush.Color == Colors.Blue);
                Verify.IsTrue(testCondition, "Default foreground color of the BreadcrumbBarItem should not have been [blue].");

                testCondition = breadcrumbNode2.Foreground is SolidColorBrush brush2 && brush2.Color == Colors.Blue;
                Verify.IsTrue(testCondition, "The foreground color of the BreadcrumbBarItem should have been [blue].");
            });
        }

        [TestMethod]
        public void VerifyNumericItemsSource()
        {
            BreadcrumbBar breadcrumb = null;
            BreadcrumbBar breadcrumb2 = null;
            RunOnUIThread.Execute(() =>
            {
                // Set a custom ItemTemplate to be wrapped in a BreadcrumbBarItem.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}'/>
                        </DataTemplate>");

                breadcrumb = new BreadcrumbBar();
                breadcrumb.ItemsSource = new List<int>() { 1, 2 };
                breadcrumb.ItemTemplate = itemTemplate;

                breadcrumb2 = new BreadcrumbBar();
                breadcrumb2.ItemsSource = new List<float>() { 1.4f, 4.5f };
                breadcrumb2.ItemTemplate = itemTemplate;

                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                stackPanel.Children.Add(breadcrumb2);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater could not be retrieved");

                ItemsRepeater breadcrumbItemsRepeater2 = (ItemsRepeater)breadcrumb2.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater2, "The underlying items repeater could not be retrieved");

                var breadcrumbNode1 = breadcrumbItemsRepeater.TryGetElement(1) as BreadcrumbBarItem;
                var breadcrumbNode2 = breadcrumbItemsRepeater2.TryGetElement(1) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode1, "Our custom ItemTemplate should have been wrapped in a BreadcrumbBarItem.");
                Verify.IsNotNull(breadcrumbNode2, "Our custom ItemTemplate should have been wrapped in a BreadcrumbBarItem.");
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyLongBreadcrumbTrimsWithinRemainingWidth()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
                {
                    var breadcrumb = CreateTextBreadcrumb(new[] { "Root", "Parent", new string('W', 100) });
                    breadcrumb.FlowDirection = flowDirection;
                    breadcrumb.Width = 2000;
                    Content = breadcrumb;
                    Content.UpdateLayout();

                    var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                    var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                    var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(3);
                    var presenter = (ContentPresenter)lastItem.FindVisualChildByName("PART_LastItemContentPresenter");
                    var text = (TextBlock)presenter.FindVisualChildByName("CrumbText");
                    double naturalWidth = lastItem.DesiredSize.Width;

                    Verify.IsFalse(text.IsTextTrimmed);
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width);

                    breadcrumb.Width = 200;
                    Content.UpdateLayout();

                    var ellipsisSlot = LayoutInformation.GetLayoutSlot(ellipsis);
                    var lastSlot = LayoutInformation.GetLayoutSlot(lastItem);
                    Verify.IsGreaterThan(ellipsisSlot.Width, 0.0);
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(1)).Width);
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(2)).Width);
                    Verify.IsTrue(lastSlot.Width <= breadcrumb.ActualWidth - ellipsisSlot.Width + 1);
                    Verify.IsTrue(lastSlot.X + lastSlot.Width <= breadcrumb.ActualWidth + 1);
                    Verify.IsTrue(text.IsTextTrimmed);
                    VerifyTextIsInsideBreadcrumb(text, repeater);

                    breadcrumb.Width = 2000;
                    Content.UpdateLayout();

                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width);
                    Verify.AreEqual(naturalWidth, lastItem.DesiredSize.Width);
                    Verify.IsFalse(text.IsTextTrimmed);
                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(1)).Width, 0.0);

                    breadcrumb.Width = 200;
                    Content.UpdateLayout();
                    Verify.AreEqual(lastSlot, LayoutInformation.GetLayoutSlot(lastItem));

                    breadcrumb.Width = ellipsisSlot.Width / 2;
                    Content.UpdateLayout();
                    double pixelWidth = 1 / breadcrumb.XamlRoot.RasterizationScale;
                    Verify.IsTrue(LayoutInformation.GetLayoutSlot(lastItem).Width <= pixelWidth + 0.001,
                        "A tiny bar may leave at most one physical pixel after layout rounding.");

                    breadcrumb.Width = 0;
                    Content.UpdateLayout();
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(lastItem).Width);
                }
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyOverflowPreservesFullyVisibleBreadcrumbs()
        {
            RunOnUIThread.Execute(() =>
            {
                var breadcrumb = CreateTextBreadcrumb(new[] { new string('W', 100), "Parent", "Current" });
                breadcrumb.Width = 2000;
                Content = breadcrumb;
                Content.UpdateLayout();

                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                var parentItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(3);
                double parentWidth = parentItem.DesiredSize.Width;
                double lastWidth = lastItem.DesiredSize.Width;

                breadcrumb.Width = ellipsis.DesiredSize.Width + parentWidth + lastWidth + 1;
                Content.UpdateLayout();

                Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ellipsis).Width, 0.0);
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(1)).Width);
                Verify.AreEqual(parentWidth, LayoutInformation.GetLayoutSlot(parentItem).Width);
                Verify.AreEqual(lastWidth, LayoutInformation.GetLayoutSlot(lastItem).Width);
                var lastSlot = LayoutInformation.GetLayoutSlot(lastItem);
                Verify.IsTrue(lastSlot.X + lastSlot.Width <= breadcrumb.ActualWidth + 1);

                var parentPresenter = (ContentPresenter)parentItem.FindVisualChildByName("PART_ItemContentPresenter");
                var lastPresenter = (ContentPresenter)lastItem.FindVisualChildByName("PART_LastItemContentPresenter");
                var parentText = (TextBlock)parentPresenter.FindVisualChildByName("CrumbText");
                var lastText = (TextBlock)lastPresenter.FindVisualChildByName("CrumbText");
                Verify.IsFalse(parentText.IsTextTrimmed);
                Verify.IsFalse(lastText.IsTextTrimmed);
                VerifyTextIsInsideBreadcrumb(parentText, repeater);
                VerifyTextIsInsideBreadcrumb(lastText, repeater);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifySingleBreadcrumbTrimsWithoutOverflow()
        {
            RunOnUIThread.Execute(() =>
            {
                var breadcrumb = CreateTextBreadcrumb(new[] { new string('W', 100) });
                breadcrumb.Width = 200;
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                Content = stackPanel;
                Content.UpdateLayout();

                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(1);
                var presenter = (ContentPresenter)lastItem.FindVisualChildByName("PART_LastItemContentPresenter");
                var text = (TextBlock)presenter.FindVisualChildByName("CrumbText");
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width);
                Verify.IsTrue(text.IsTextTrimmed);
                VerifyTextIsInsideBreadcrumb(text, repeater);

                breadcrumb.ClearValue(FrameworkElement.WidthProperty);
                stackPanel.Orientation = Orientation.Horizontal;
                Content.UpdateLayout();

                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width);
                Verify.IsFalse(text.IsTextTrimmed);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyVisibleAncestorIsConstrained()
        {
            RunOnUIThread.Execute(() =>
            {
                var breadcrumb = new BreadcrumbBar
                {
                    Width = 200,
                    ItemsSource = new[] { new string('W', 100), string.Empty },
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                            <controls:BreadcrumbBarItem Content='{Binding}'>
                                <controls:BreadcrumbBarItem.Template>
                                    <ControlTemplate TargetType='controls:BreadcrumbBarItem'>
                                        <ContentPresenter Content='{TemplateBinding Content}'>
                                            <ContentPresenter.ContentTemplate>
                                                <DataTemplate>
                                                    <TextBlock x:Name='CrumbText' Text='{Binding}' TextTrimming='CharacterEllipsis' IsTextScaleFactorEnabled='False'/>
                                                </DataTemplate>
                                            </ContentPresenter.ContentTemplate>
                                        </ContentPresenter>
                                    </ControlTemplate>
                                </controls:BreadcrumbBarItem.Template>
                            </controls:BreadcrumbBarItem>
                        </DataTemplate>")
                };
                Content = breadcrumb;
                Content.UpdateLayout();

                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var parentItem = (BreadcrumbBarItem)repeater.TryGetElement(1);
                var text = (TextBlock)parentItem.FindVisualChildByName("CrumbText");
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(0)).Width);
                Verify.IsTrue(LayoutInformation.GetLayoutSlot(parentItem).Width <= breadcrumb.ActualWidth + 1);
                Verify.IsTrue(text.IsTextTrimmed);
                VerifyTextIsInsideBreadcrumb(text, repeater);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyConstrainedBreadcrumbUpdatesDesiredHeight()
        {
            RunOnUIThread.Execute(() =>
            {
                var breadcrumb = new BreadcrumbBar
                {
                    Width = 2000,
                    ItemsSource = new[] { "Root", string.Join(" ", Enumerable.Repeat("Folder", 30)) },
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' TextWrapping='Wrap' FontSize='14' IsTextScaleFactorEnabled='False'/>
                        </DataTemplate>")
                };
                Content = breadcrumb;
                Content.UpdateLayout();

                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                double naturalHeight = lastItem.DesiredSize.Height;

                breadcrumb.Width = 200;
                Content.UpdateLayout();

                Verify.IsGreaterThan(lastItem.DesiredSize.Height, naturalHeight);
                Verify.IsTrue(breadcrumb.DesiredSize.Height >= lastItem.DesiredSize.Height);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyHiddenBreadcrumbDoesNotWrap()
        {
            RunOnUIThread.Execute(() =>
            {
                var breadcrumb = new BreadcrumbBar
                {
                    Width = 2000,
                    ItemsSource = new[] { string.Join(" ", Enumerable.Repeat("Ancestor", 100)), "Current" },
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' TextWrapping='Wrap' FontSize='14' IsTextScaleFactorEnabled='False'/>
                        </DataTemplate>")
                };
                Content = breadcrumb;
                Content.UpdateLayout();
                double naturalHeight = breadcrumb.DesiredSize.Height;

                breadcrumb.Width = 200;
                Content.UpdateLayout();

                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(1)).Width);
                Verify.AreEqual(naturalHeight, breadcrumb.DesiredSize.Height);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyBreadcrumbMeasureCachingDuringResize()
        {
            BreadcrumbBar breadcrumb = null;
            ItemsRepeater repeater = null;
            MeasureCountingElement rootItem = null;
            MeasureCountingElement parentItem = null;
            MeasureCountingElement lastItem = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = new BreadcrumbBar
                {
                    Width = 10000,
                    ItemsSource = new[] { "Root", "Parent", "Current" }
                };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                rootItem = new MeasureCountingElement(50);
                parentItem = new MeasureCountingElement(60);
                lastItem = new MeasureCountingElement(500);
                ((BreadcrumbBarItem)repeater.TryGetElement(1)).Content = rootItem;
                ((BreadcrumbBarItem)repeater.TryGetElement(2)).Content = parentItem;
                ((BreadcrumbBarItem)repeater.TryGetElement(3)).Content = lastItem;
                Content.UpdateLayout();

                int rootMeasureCount = rootItem.MeasureCount;
                int parentMeasureCount = parentItem.MeasureCount;

                foreach (double width in new[] { 1200.0, 1100.0, 1000.0 })
                {
                    lastItem.MeasureCount = 0;
                    breadcrumb.Width = width;
                    Content.UpdateLayout();

                    Verify.AreEqual(rootMeasureCount, rootItem.MeasureCount);
                    Verify.AreEqual(parentMeasureCount, parentItem.MeasureCount);
                    Verify.AreEqual(1, lastItem.MeasureCount, "The last item should receive one final constraint, even when everything fits.");
                }

                int lastMeasureCount = lastItem.MeasureCount;

                breadcrumb.Width = 200;
                Content.UpdateLayout();

                Verify.AreEqual(rootMeasureCount, rootItem.MeasureCount, "An unchanged ancestor should reuse its natural measurement.");
                Verify.AreEqual(parentMeasureCount, parentItem.MeasureCount, "An unchanged ancestor should reuse its natural measurement.");
                Verify.AreEqual(lastMeasureCount + 1, lastItem.MeasureCount, "The first shrink should only add the constrained measurement.");

                foreach (double width in new[] { 180.0, 160.0, 140.0 })
                {
                    lastItem.MeasureCount = 0;
                    breadcrumb.Width = width;
                    Content.UpdateLayout();

                    Verify.AreEqual(rootMeasureCount, rootItem.MeasureCount);
                    Verify.AreEqual(parentMeasureCount, parentItem.MeasureCount);
                    Verify.AreEqual(1, lastItem.MeasureCount, "The last item should only be measured at its final constraint.");
                }

                breadcrumb.Width = 0;
                Content.UpdateLayout();
                rootItem.MeasureCount = 0;
                parentItem.MeasureCount = 0;
                lastItem.MeasureCount = 0;
                repeater.InvalidateMeasure();
                Content.UpdateLayout();

                Verify.AreEqual(0, rootItem.MeasureCount, "Repeated zero-width layout should reuse cached measurements.");
                Verify.AreEqual(0, parentItem.MeasureCount);
                Verify.AreEqual(0, lastItem.MeasureCount);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Data:ItemCount", "{1,3}")]
        public void VerifyConstrainedBreadcrumbCanReduceDesiredHeight()
        {
            int itemCount = Convert.ToInt32(TestContext.DataRow["ItemCount"]);

            RunOnUIThread.Execute(() =>
            {
                var breadcrumb = new BreadcrumbBar
                {
                    Width = 200,
                    ItemsSource = Enumerable.Range(0, itemCount).Select(index => "Item " + index).ToArray(),
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                            <controls:BreadcrumbBarItem>
                                <controls:BreadcrumbBarItem.Template>
                                    <ControlTemplate TargetType='controls:BreadcrumbBarItem'>
                                        <Viewbox>
                                            <Border Width='500' Height='500' Background='CornflowerBlue'/>
                                        </Viewbox>
                                    </ControlTemplate>
                                </controls:BreadcrumbBarItem.Template>
                            </controls:BreadcrumbBarItem>
                        </DataTemplate>")
                };
                var followingContent = new Border { Height = 20 };
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                stackPanel.Children.Add(followingContent);
                Content = stackPanel;
                Content.UpdateLayout();

                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(itemCount);

                if (itemCount == 1)
                {
                    Verify.AreEqual(200.0, lastItem.DesiredSize.Height);
                }

                Verify.AreEqual(200.0, breadcrumb.DesiredSize.Height,
                    "The bar should use the constrained height, not the Viewbox's natural height.");
                Verify.AreEqual(200.0, LayoutInformation.GetLayoutSlot(followingContent).Y,
                    "Following content should not be displaced by the natural Viewbox height.");
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Data:Parent", "{i,C:}")]
        public void VerifyNarrowInlineAncestorRemainsReadable()
        {
            string parent = (string)TestContext.DataRow["Parent"];
            bool optimizedStyles = ((string)TestContext.DataRow["XamlOptionalChanges"]).Contains("DefaultStyleOptimizations:true");

            RunOnUIThread.Execute(() =>
            {
                foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
                {
                    var breadcrumb = CreateTextBreadcrumb(new[] { parent, new string('W', 100) });
                    breadcrumb.FlowDirection = flowDirection;
                    breadcrumb.Width = 2000;
                    Content = breadcrumb;
                    Content.UpdateLayout();

                    var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                    var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                    var ancestor = (BreadcrumbBarItem)repeater.TryGetElement(1);
                    var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                    string expectedStyle = optimizedStyles ? "generic_perf2026.xaml" : "generic.xaml";
                    Verify.IsTrue(ancestor.DefaultStyleResourceUri.AbsoluteUri.EndsWith("/" + expectedStyle, StringComparison.Ordinal),
                        "The control must actually load the template variant selected by the test.");
                    Log.Comment($"Actual ancestor style: {ancestor.DefaultStyleResourceUri.AbsoluteUri}");
                    double naturalWidth = ancestor.DesiredSize.Width;
                    Verify.IsTrue(double.IsNaN(ancestor.Width), "The ancestor must not have an artificial width.");
                    Verify.IsTrue(naturalWidth < ellipsis.DesiredSize.Width,
                        "This readable ancestor should naturally cost less than the overflow button.");

                    var presenter = (ContentPresenter)ancestor.FindVisualChildByName("PART_ItemContentPresenter");
                    var label = (TextBlock)presenter.FindVisualChildByName("CrumbText");
                    var chevron = (TextBlock)ancestor.FindVisualChildByName("PART_ChevronTextBlock");
                    var lastPresenter = (ContentPresenter)lastItem.FindVisualChildByName("PART_LastItemContentPresenter");
                    var lastLabel = (TextBlock)lastPresenter.FindVisualChildByName("CrumbText");
                    double tolerance = 1 / breadcrumb.XamlRoot.RasterizationScale + 0.001;
                    UIElement coordinateRoot = breadcrumb.XamlRoot.Content;
                    Rect GetBounds(FrameworkElement element) => element.TransformToVisual(coordinateRoot)
                        .TransformBounds(new Rect(0, 0, element.ActualWidth, element.ActualHeight));
                    double GetGap(Rect first, Rect second) => Math.Max(
                        second.X - (first.X + first.Width), first.X - (second.X + second.Width));
                    double normalParentGap = GetGap(GetBounds(label), GetBounds(chevron));
                    double normalTitleGap = GetGap(GetBounds(chevron), GetBounds(lastLabel));

                    breadcrumb.Width = 200;
                    Content.UpdateLayout();

                    var ancestorBounds = GetBounds(ancestor);
                    var labelBounds = GetBounds(label);
                    var chevronBounds = GetBounds(chevron);
                    var lastBounds = GetBounds(lastLabel);
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width);
                    Verify.AreEqual(parent, label.Text);
                    Verify.IsFalse(label.IsTextTrimmed);
                    Verify.IsGreaterThan(label.ActualWidth, 0.0);
                    Verify.IsTrue(ancestor.ActualWidth + tolerance >= naturalWidth);
                    Verify.IsTrue(labelBounds.X >= ancestorBounds.X - tolerance);
                    Verify.IsTrue(labelBounds.X + labelBounds.Width <= ancestorBounds.X + ancestorBounds.Width + tolerance);
                    Verify.IsTrue(chevronBounds.X >= ancestorBounds.X - tolerance);
                    Verify.IsTrue(chevronBounds.X + chevronBounds.Width <= ancestorBounds.X + ancestorBounds.Width + tolerance);
                    Verify.IsTrue(labelBounds.X + labelBounds.Width <= chevronBounds.X + tolerance ||
                        chevronBounds.X + chevronBounds.Width <= labelBounds.X + tolerance);
                    Verify.IsGreaterThan(chevron.Padding.Left, 0.0);
                    Verify.IsGreaterThan(chevron.Padding.Right, 0.0);

                    double glyphGap = Math.Max(
                        lastBounds.X - (chevronBounds.X + chevronBounds.Width - chevron.Padding.Right),
                        chevronBounds.X + chevron.Padding.Left - (lastBounds.X + lastBounds.Width));
                    Verify.IsTrue(glyphGap >= Math.Min(chevron.Padding.Left, chevron.Padding.Right) - tolerance,
                        "The separator must retain its normal padding before the final title.");
                    Verify.IsTrue(Math.Abs(GetGap(labelBounds, chevronBounds) - normalParentGap) <= tolerance,
                        "Parent-to-separator spacing should match the unconstrained layout.");
                    Verify.IsTrue(Math.Abs(GetGap(chevronBounds, lastBounds) - normalTitleGap) <= tolerance,
                        "Separator-to-title spacing should match the unconstrained layout.");
                    Log.Comment($"Readable parent={parent}, flow={flowDirection}, S={naturalWidth}, E={ellipsis.DesiredSize.Width}, " +
                        $"label={labelBounds}, separator={chevronBounds}, title={lastBounds}, " +
                        $"parentGap={GetGap(labelBounds, chevronBounds)}, referenceParentGap={normalParentGap}, " +
                        $"titleGap={GetGap(chevronBounds, lastBounds)}, referenceTitleGap={normalTitleGap}, glyphGap={glyphGap}");
                }
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyWideAncestorPreservesCurrentItemSpace()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
                {
                    var breadcrumb = CreateTextBreadcrumb(new[] { "Documents", new string('W', 100) });
                    breadcrumb.FlowDirection = flowDirection;
                    breadcrumb.Width = 200;
                    Content = breadcrumb;
                    Content.UpdateLayout();

                    var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                    var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                    var ancestor = (BreadcrumbBarItem)repeater.TryGetElement(1);
                    var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                    var presenter = (ContentPresenter)lastItem.FindVisualChildByName("PART_LastItemContentPresenter");
                    var text = (TextBlock)presenter.FindVisualChildByName("CrumbText");
                    double inlineWidth = breadcrumb.Width - ancestor.DesiredSize.Width;
                    double overflowWidth = breadcrumb.Width - ellipsis.DesiredSize.Width;
                    double uncappedTextWidth = text.ActualWidth;

                    Verify.IsTrue(double.IsNaN(ancestor.Width));
                    Verify.AreEqual(double.PositiveInfinity, lastItem.MaxWidth);
                    Verify.IsGreaterThan(ancestor.DesiredSize.Width, ellipsis.DesiredSize.Width);
                    Verify.IsGreaterThan(lastItem.DesiredSize.Width, inlineWidth);
                    Verify.IsTrue(lastItem.DesiredSize.Width <= overflowWidth,
                        "The current item must be constrained to the space after overflow.");
                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ellipsis).Width, 0.0);
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ancestor).Width,
                        "A wider parent must give way to overflow when the current item needs the space.");
                    Verify.IsTrue(text.IsTextTrimmed);
                    VerifyTextIsInsideBreadcrumb(text, repeater);

                    foreach (bool fitsInline in new[] { true, false })
                    {
                        lastItem.MaxWidth = fitsInline ? inlineWidth - 1 : (inlineWidth + overflowWidth) / 2;
                        Content.UpdateLayout();

                        Verify.IsTrue(lastItem.DesiredSize.Width <= lastItem.MaxWidth);
                        Verify.AreEqual(!fitsInline, LayoutInformation.GetLayoutSlot(ellipsis).Width > 0);
                        Verify.AreEqual(fitsInline, LayoutInformation.GetLayoutSlot(ancestor).Width > 0);
                        Verify.IsGreaterThan(uncappedTextWidth, text.ActualWidth,
                            "An explicit MaxWidth, not the parent, should limit the title.");
                        Verify.IsTrue(text.IsTextTrimmed);
                        VerifyTextIsInsideBreadcrumb(text, repeater);
                        Log.Comment($"Wide parent flow={flowDirection}, style={ancestor.DefaultStyleResourceUri}, " +
                            $"S={ancestor.DesiredSize.Width}, E={ellipsis.DesiredSize.Width}, " +
                            $"MaxWidth={lastItem.MaxWidth}, title={lastItem.DesiredSize.Width}, " +
                            $"overflow={LayoutInformation.GetLayoutSlot(ellipsis).Width > 0}");
                    }

                    lastItem.MaxWidth = double.PositiveInfinity;
                    Content.UpdateLayout();

                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ellipsis).Width, 0.0);
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ancestor).Width);
                    Verify.AreEqual(uncappedTextWidth, text.ActualWidth,
                        "Removing the explicit cap must restore all the space available after overflow.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Data:Change", "{MaxWidth,Content,TemplateText}")]
        [TestProperty("Data:Ancestors", "{Narrow,Wide}")]
        public void VerifyOverflowUpdatesAfterLastItemChanges()
        {
            bool narrowAncestors = (string)TestContext.DataRow["Ancestors"] == "Narrow";
            string shortContent = new string('W', narrowAncestors ? 13 : 7);
            string longContent = new string('W', 100);
            string change = (string)TestContext.DataRow["Change"];
            BreadcrumbBar breadcrumb = null;
            BreadcrumbBar freshBreadcrumb = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = CreateTextBreadcrumb(new[] { "i", shortContent });
                breadcrumb.Width = 2000;
                freshBreadcrumb = CreateTextBreadcrumb(new[] { "i", shortContent });
                freshBreadcrumb.Width = 2000;
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                stackPanel.Children.Add(freshBreadcrumb);
                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                var ancestor = (BreadcrumbBarItem)repeater.TryGetElement(1);
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                // Artificial bounds isolate the size-cache regression; natural label visibility
                // and separator spacing are verified by VerifyNarrowInlineAncestorRemainsReadable.
                ancestor.Width = narrowAncestors ? 10 : 80;
                Content.UpdateLayout();

                double shortContentWidth = lastItem.DesiredSize.Width;
                Verify.AreEqual(narrowAncestors, ancestor.DesiredSize.Width < ellipsis.DesiredSize.Width);
                Verify.IsTrue(shortContentWidth + ancestor.DesiredSize.Width <= 200,
                    "The short content and ancestor must fit without overflow.");

                if (narrowAncestors)
                {
                    Verify.IsTrue(shortContentWidth + ellipsis.DesiredSize.Width > 200,
                        "The short content must still be constrained if the stale overflow button remains.");
                }

                lastItem.Content = longContent;
                breadcrumb.Width = 200;
                Content.UpdateLayout();

                var presenter = (ContentPresenter)lastItem.FindVisualChildByName("PART_LastItemContentPresenter");
                var text = (TextBlock)presenter.FindVisualChildByName("CrumbText");
                Verify.AreEqual(!narrowAncestors, LayoutInformation.GetLayoutSlot(ellipsis).Width > 0);
                Verify.AreEqual(narrowAncestors, LayoutInformation.GetLayoutSlot(ancestor).Width > 0);
                Verify.IsTrue(text.IsTextTrimmed);

                switch (change)
                {
                    case "MaxWidth":
                        lastItem.MaxWidth = 200 - ancestor.DesiredSize.Width;
                        break;
                    case "Content":
                        lastItem.Content = shortContent;
                        break;
                    case "TemplateText":
                        text.Text = shortContent;
                        break;
                    default:
                        throw new InvalidOperationException("Unexpected change: " + change);
                }

                Content.UpdateLayout();

                Verify.AreEqual(200.0, breadcrumb.ActualWidth);
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width,
                    "Overflow should disappear without resizing the bar or explicitly invalidating its measure.");
                Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ancestor).Width, 0.0);

                if (change != "MaxWidth")
                {
                    Verify.IsFalse(text.IsTextTrimmed, "The short content fits without trimming once overflow is removed.");
                }

                var freshRepeater = (ItemsRepeater)freshBreadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var freshAncestor = (BreadcrumbBarItem)freshRepeater.TryGetElement(1);
                var freshLastItem = (BreadcrumbBarItem)freshRepeater.TryGetElement(2);
                freshAncestor.Width = ancestor.Width;
                freshBreadcrumb.Width = 200;

                if (change == "MaxWidth")
                {
                    freshLastItem.Content = longContent;
                    freshLastItem.MaxWidth = lastItem.MaxWidth;
                }

                Content.UpdateLayout();

                Verify.AreEqual(LayoutInformation.GetLayoutSlot((FrameworkElement)freshRepeater.TryGetElement(0)).Width,
                    LayoutInformation.GetLayoutSlot(ellipsis).Width, "Cached and fresh overflow states should agree.");
                Verify.AreEqual(freshLastItem.DesiredSize, lastItem.DesiredSize,
                    "Cached and fresh item measurements should agree after the change.");
                VerifyTextIsInsideBreadcrumb(text, repeater);

                if (change == "MaxWidth")
                {
                    lastItem.MaxWidth = double.PositiveInfinity;
                }
                else if (change == "Content")
                {
                    lastItem.Content = longContent;
                }
                else
                {
                    text.Text = longContent;
                }

                Content.UpdateLayout();

                Verify.AreEqual(!narrowAncestors, LayoutInformation.GetLayoutSlot(ellipsis).Width > 0);
                Verify.AreEqual(narrowAncestors, LayoutInformation.GetLayoutSlot(ancestor).Width > 0);
                Verify.IsTrue(text.IsTextTrimmed);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyZeroWidthOverflowUsesConstrainedAncestorWidth()
        {
            BreadcrumbBar breadcrumb = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = CreateTextBreadcrumb(new[] { "x", "Ancestor", "Current" });
                breadcrumb.Width = 200;
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var ellipsis = (BreadcrumbBarItem)repeater.TryGetElement(0);
                var firstItem = (BreadcrumbBarItem)repeater.TryGetElement(1);
                var oversizedItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(3);
                ellipsis.Width = 0;
                firstItem.Width = 10;
                lastItem.Width = 0;
                oversizedItem.ContentTemplate = null;
                oversizedItem.Content = new MeasureCountingElement(500, 20);
                Content.UpdateLayout();

                Verify.IsTrue(firstItem.DesiredSize.Width + oversizedItem.DesiredSize.Width <= 200);
                Verify.AreEqual(10.0, LayoutInformation.GetLayoutSlot(firstItem).Width,
                    "The first item should fit after constraining the oversized ancestor.");
                Verify.AreEqual(10.0, LayoutInformation.GetLayoutSlot(oversizedItem).X);
                var slot = LayoutInformation.GetLayoutSlot(oversizedItem);
                Verify.IsTrue(slot.X + slot.Width <= breadcrumb.ActualWidth + 1);
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyOverflowUsesFinalMeasuredWidth()
        {
            BreadcrumbBar breadcrumb = null;
            BreadcrumbBar freshBreadcrumb = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = CreateTextBreadcrumb(new[] { "i", "Current" });
                freshBreadcrumb = CreateTextBreadcrumb(new[] { "i", "Current" });
                breadcrumb.Width = 200;
                freshBreadcrumb.Width = 200;
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                stackPanel.Children.Add(freshBreadcrumb);
                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var ancestor = (BreadcrumbBarItem)repeater.TryGetElement(1);
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(2);
                var content = new MeasureCountingElement(500, 8);
                ancestor.Width = 40;
                lastItem.ContentTemplate = null;
                lastItem.Content = content;
                Content.UpdateLayout();

                double measuredWidth = content.DesiredSize.Width;
                Verify.IsGreaterThan(ancestor.DesiredSize.Width,
                    ((BreadcrumbBarItem)repeater.TryGetElement(0)).DesiredSize.Width);
                Verify.IsTrue(ancestor.DesiredSize.Width + lastItem.DesiredSize.Width <= 200,
                    "The final measured sizes must fit even though the natural content does not.");
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(0)).Width);
                Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ancestor).Width, 0.0);

                content.NaturalWidth = measuredWidth;
                Content.UpdateLayout();
                Verify.AreEqual(measuredWidth, content.DesiredSize.Width,
                    "This change must collide with the old constrained desired width.");

                var freshRepeater = (ItemsRepeater)freshBreadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                ((BreadcrumbBarItem)freshRepeater.TryGetElement(1)).Width = 40;
                var freshLastItem = (BreadcrumbBarItem)freshRepeater.TryGetElement(2);
                freshLastItem.ContentTemplate = null;
                freshLastItem.Content = new MeasureCountingElement(measuredWidth, 8);
                Content.UpdateLayout();

                Verify.AreEqual(LayoutInformation.GetLayoutSlot((FrameworkElement)freshRepeater.TryGetElement(0)).Width,
                    LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(0)).Width);
                Verify.AreEqual(freshLastItem.DesiredSize, lastItem.DesiredSize,
                    "An unchanged constrained size must produce the same result as a fresh layout.");
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyScalingContentMatchesFreshLayout()
        {
            BreadcrumbBar breadcrumb = null;
            BreadcrumbBar freshBreadcrumb = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = CreateScalingBreadcrumb(500);
                freshBreadcrumb = CreateScalingBreadcrumb(100);
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);
                stackPanel.Children.Add(freshBreadcrumb);
                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(1);
                var viewbox = (Viewbox)lastItem.FindVisualChildByName("ScalingRoot");
                var child = (Border)viewbox.Child;
                child.Width = 100;
                child.Height = 100;
                Content.UpdateLayout();

                Verify.AreEqual(200.0, breadcrumb.DesiredSize.Height,
                    "Scaling content should use its available width, not its intrinsic width.");
                Verify.AreEqual(200.0, freshBreadcrumb.DesiredSize.Height);
                Verify.AreEqual(freshBreadcrumb.DesiredSize, breadcrumb.DesiredSize,
                    "Cached and fresh Viewbox content should have the same layout.");
            });
        }

        private static BreadcrumbBar CreateScalingBreadcrumb(double size)
        {
            return new BreadcrumbBar
            {
                Width = 200,
                ItemsSource = new[] { size },
                ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                    xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <controls:BreadcrumbBarItem>
                            <controls:BreadcrumbBarItem.Template>
                                <ControlTemplate TargetType='controls:BreadcrumbBarItem'>
                                    <Viewbox x:Name='ScalingRoot'>
                                        <Border Width='{Binding}' Height='{Binding}' Background='CornflowerBlue'/>
                                    </Viewbox>
                                </ControlTemplate>
                            </controls:BreadcrumbBarItem.Template>
                        </controls:BreadcrumbBarItem>
                    </DataTemplate>")
            };
        }

        private partial class MeasureCountingElement : FrameworkElement
        {
            private double _naturalWidth;
            private readonly double _constrainedWidthReduction;

            public MeasureCountingElement(double naturalWidth, double constrainedWidthReduction = 0)
            {
                _naturalWidth = naturalWidth;
                _constrainedWidthReduction = constrainedWidthReduction;
            }

            public int MeasureCount { get; set; }

            public double NaturalWidth
            {
                get => _naturalWidth;
                set
                {
                    _naturalWidth = value;
                    InvalidateMeasure();
                }
            }

            protected override Size MeasureOverride(Size availableSize)
            {
                ++MeasureCount;
                double width = _naturalWidth <= availableSize.Width
                    ? _naturalWidth
                    : Math.Max(0, availableSize.Width - _constrainedWidthReduction);
                return new Size(width, 20);
            }
        }

        private static BreadcrumbBar CreateTextBreadcrumb(IEnumerable<string> items)
        {
            return new BreadcrumbBar
            {
                ItemsSource = items,
                ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBlock x:Name='CrumbText' Text='{Binding}' TextTrimming='CharacterEllipsis' FontSize='14' IsTextScaleFactorEnabled='False'/>
                    </DataTemplate>")
            };
        }

        private static void VerifyTextIsInsideBreadcrumb(TextBlock text, ItemsRepeater repeater)
        {
            var bounds = text.TransformToVisual(repeater).TransformBounds(new Rect(0, 0, text.ActualWidth, text.ActualHeight));
            Verify.IsTrue(bounds.X >= -1);
            Verify.IsTrue(bounds.X + bounds.Width <= repeater.ActualWidth + 1);
        }

        class MockClass
        {
            public string MockProperty { get; set; }

            public MockClass()
            {
            }
        };

        [TestMethod]
        public void VerifyObjectItemsSource()
        {
            BreadcrumbBar breadcrumb = null;
            RunOnUIThread.Execute(() =>
            {
                // Set a custom ItemTemplate to be wrapped in a BreadcrumbBarItem.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                            xmlns:local='using:Microsoft.UI.Xaml.Tests.MUXControls.ApiTests'>
                            <controls:BreadcrumbBarItem Content='{Binding}'>
                                <controls:BreadcrumbBarItem.ContentTemplate>
                                    <DataTemplate>
                                        <TextBlock Text='{Binding MockProperty}'/>
                                    </DataTemplate>
                                </controls:BreadcrumbBarItem.ContentTemplate>
                            </controls:BreadcrumbBarItem>
                        </DataTemplate>");
              

                breadcrumb = new BreadcrumbBar();
                breadcrumb.ItemsSource = new List<MockClass>() { 
                    new MockClass { MockProperty = "Node 1" }, 
                    new MockClass { MockProperty = "Node 2" },
                };
                breadcrumb.ItemTemplate = itemTemplate;

                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater could not be retrieved");

                var breadcrumbNode1 = breadcrumbItemsRepeater.TryGetElement(1) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode1, "Our custom ItemTemplate should have been wrapped in a BreadcrumbBarItem.");
            });
        }

        [TestMethod]
        public void VerifyDropdownItemTemplate()
        {
            BreadcrumbBar breadcrumb = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = new BreadcrumbBar();
                breadcrumb.ItemsSource = new List<MockClass>() {
                    new MockClass { MockProperty = "Node 1" },
                    new MockClass { MockProperty = "Node 2" },
                };

                // Set a custom ItemTemplate to be wrapped in a BreadcrumbBarItem.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                            xmlns:local='using:Microsoft.UI.Xaml.Tests.MUXControls.ApiTests'>
                            <controls:BreadcrumbBarItem Content='{Binding}'>
                                <controls:BreadcrumbBarItem.ContentTemplate>
                                    <DataTemplate>
                                        <TextBlock Text='{Binding MockProperty}'/>
                                    </DataTemplate>
                                </controls:BreadcrumbBarItem.ContentTemplate>
                            </controls:BreadcrumbBarItem>
                        </DataTemplate>");

                breadcrumb.ItemTemplate = itemTemplate;

                var stackPanel = new StackPanel();
                stackPanel.Width = 60;
                stackPanel.Children.Add(breadcrumb);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            Button ellipsisButton = null;
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater (1) could not be retrieved");

                var breadcrumbNode1 = breadcrumbItemsRepeater.TryGetElement(0) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode1, "Our custom ItemTemplate (1) should have been wrapped in a BreadcrumbBarItem.");

                ellipsisButton = (Button)breadcrumbNode1.FindVisualChildByName("PART_ItemButton");
                Verify.IsNotNull(ellipsisButton, "The ellipsis item (1) could not be retrieved");

                var automationPeer = new ButtonAutomationPeer(ellipsisButton);
                var invokationPattern = automationPeer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                invokationPattern?.Invoke();                          
            });

            // GetOpenPopups returns empty list in RS3. The scenario works, this just seems to be a
            // test/infra issue in RS3, so filtering it out for now.
            if (PlatformConfiguration.IsOsVersionGreaterThan(OSVersion.Redstone3))
            {
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var flyout = VisualTreeHelper.GetOpenPopupsForXamlRoot(Content.XamlRoot).Last();
                    Verify.IsNotNull(flyout, "Flyout could not be retrieved");
                    var ellipsisItemsRepeater = TestUtilities.FindDescendents<ItemsRepeater>(flyout).Single();
                    Verify.IsNotNull(ellipsisItemsRepeater, "The underlying flyout items repeater (1) could not be retrieved");

                    ellipsisItemsRepeater.Loaded += (object sender, RoutedEventArgs e) =>
                    {
                        TextBlock ellipsisNode1 = ellipsisItemsRepeater.TryGetElement(0) as TextBlock;
                        Verify.IsNotNull(ellipsisNode1, "Our flyout ItemTemplate (1) should have been wrapped in a TextBlock.");

                    // change this conditions
                    bool testCondition = !(ellipsisNode1.Foreground is SolidColorBrush brush && brush.Color == Colors.Blue);
                        Verify.IsTrue(testCondition, "Default foreground color of the BreadcrumbBarItem should not have been [blue].");
                    };
                });
            }
        }

        [TestMethod]
        public void VerifyDropdownItemTemplateWithNoControl()
        {
            BreadcrumbBar breadcrumb = null;

            RunOnUIThread.Execute(() =>
            {
                breadcrumb = new BreadcrumbBar();
                breadcrumb.ItemsSource = new List<string>() { "Node 1", "Node 2" };

                // Set a custom ItemTemplate to be wrapped in a BreadcrumbBarItem.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}'/>
                        </DataTemplate>");

                breadcrumb.ItemTemplate = itemTemplate;

                var stackPanel = new StackPanel();
                stackPanel.Width = 60;
                stackPanel.Children.Add(breadcrumb);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            Button ellipsisButton = null;
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater (1) could not be retrieved");

                var breadcrumbNode1 = breadcrumbItemsRepeater.TryGetElement(0) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode1, "Our custom ItemTemplate (1) should have been wrapped in a BreadcrumbBarItem.");

                ellipsisButton = (Button)breadcrumbNode1.FindVisualChildByName("PART_ItemButton");
                Verify.IsNotNull(ellipsisButton, "The ellipsis item (1) could not be retrieved");

                var automationPeer = new ButtonAutomationPeer(ellipsisButton);
                var invokationPattern = automationPeer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                invokationPattern?.Invoke();
            });

            // GetOpenPopups returns empty list in RS3. The scenario works, this just seems to be a
            // test/infra issue in RS3, so filtering it out for now.
            if (PlatformConfiguration.IsOsVersionGreaterThan(OSVersion.Redstone3))
            {
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var flyout = VisualTreeHelper.GetOpenPopupsForXamlRoot(Content.XamlRoot).Last();
                    Verify.IsNotNull(flyout, "Flyout could not be retrieved");
                    var ellipsisItemsRepeater = TestUtilities.FindDescendents<ItemsRepeater>(flyout).Single();
                    Verify.IsNotNull(ellipsisItemsRepeater, "The underlying flyout items repeater (1) could not be retrieved");

                    ellipsisItemsRepeater.Loaded += (object sender, RoutedEventArgs e) =>
                    {
                        TextBlock ellipsisNode1 = ellipsisItemsRepeater.TryGetElement(0) as TextBlock;
                        Verify.IsNotNull(ellipsisNode1, "Our flyout ItemTemplate (1) should have been wrapped in a TextBlock.");

                    // change this conditions
                    bool testCondition = !(ellipsisNode1.Foreground is SolidColorBrush brush && brush.Color == Colors.Blue);
                        Verify.IsTrue(testCondition, "Default foreground color of the BreadcrumbBarItem should not have been [blue].");
                    };
                });
            }
        }

        [TestMethod]
        public void VerifyCollectionChangeGetsRespected()
        {
            BreadcrumbBar breadcrumb = null;
            ItemsRepeater breadcrumbItemsRepeater = null;
            RunOnUIThread.Execute(() =>
            {
                // Set a custom ItemTemplate to be wrapped in a BreadcrumbBarItem.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                            xmlns:local='using:Microsoft.UI.Xaml.Tests.MUXControls.ApiTests'>
                            <controls:BreadcrumbBarItem Content='{Binding}'>
                                <controls:BreadcrumbBarItem.ContentTemplate>
                                    <DataTemplate>
                                        <TextBlock Text='{Binding MockProperty}'/>
                                    </DataTemplate>
                                </controls:BreadcrumbBarItem.ContentTemplate>
                            </controls:BreadcrumbBarItem>
                        </DataTemplate>");


                breadcrumb = new BreadcrumbBar();
                breadcrumb.ItemsSource = new List<MockClass>() {
                    new MockClass { MockProperty = "Node 1" },
                    new MockClass { MockProperty = "Node 2" },
                };
                breadcrumb.ItemTemplate = itemTemplate;

                var stackPanel = new StackPanel();
                stackPanel.Children.Add(breadcrumb);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                breadcrumbItemsRepeater = (ItemsRepeater)breadcrumb.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(breadcrumbItemsRepeater, "The underlying items repeater could not be retrieved");

                var breadcrumbNode2 = breadcrumbItemsRepeater.TryGetElement(1) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode2, "Our custom ItemTemplate should have been wrapped in a BreadcrumbBarItem.");

                breadcrumb.ItemsSource = new List<MockClass>() {
                    new MockClass { MockProperty = "Node 1" },
                    new MockClass { MockProperty = "Node 2" },
                    new MockClass { MockProperty = "Node 3" },
                    new MockClass { MockProperty = "Node 4" },
                };
            });

            IdleSynchronizer.Wait();


            RunOnUIThread.Execute(() =>
            {
                var breadcrumbNode3 = breadcrumbItemsRepeater.TryGetElement(3) as BreadcrumbBarItem;
                Verify.IsNotNull(breadcrumbNode3, "A fourth item should have been rendered by the BreadcrumControl");
            });
        }

        [TestMethod]
        public void VerifyPathChangesReuseOnlyNormalItems()
        {
            BreadcrumbBar bar = null;
            object clickedItem = null;
            int clickedIndex = -1;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar { Width = 900, ItemsSource = new[] { "A", "B", "C", "D" } };
                SetFixedBreadcrumbItemWidth(bar);
                bar.ItemClicked += (sender, args) => { clickedItem = args.Item; clickedIndex = args.Index; };
                Content = bar;
                Content.UpdateLayout();
                var repeater = GetBreadcrumbRepeater(bar);
                var normalItems = GetNormalBreadcrumbItems(repeater, 4);
                var ellipsis = repeater.TryGetElement(0);

                bar.ItemsSource = new[] { "E", "F", "G", "H" };
                Content.UpdateLayout();
                VerifyNormalBreadcrumbReuse(repeater, normalItems, 4);
                Verify.IsFalse(ReferenceEquals(ellipsis, repeater.TryGetElement(0)));
                Verify.IsFalse(normalItems.Contains((BreadcrumbBarItem)repeater.TryGetElement(0)));

                var source = new ObservableCollection<string> { "One", "Two", "Three", "Four" };
                bar.ItemsSource = source;
                Content.UpdateLayout();
                VerifyNormalBreadcrumbReuse(repeater, normalItems, 4);
                source.Add("Five");
                Content.UpdateLayout();
                source.RemoveAt(4);
                Content.UpdateLayout();
                Verify.AreEqual(4, GetNormalBreadcrumbItems(repeater, 4).Count(item => normalItems.Contains(item)));

                for (int i = 1; i <= 4; ++i)
                {
                    var item = (BreadcrumbBarItem)repeater.TryGetElement(i);
                    Verify.AreEqual(source[i - 1], item.Content);
                    Verify.AreEqual(i, Microsoft.UI.Xaml.Automation.AutomationProperties.GetPositionInSet(item));
                    Verify.AreEqual(4, Microsoft.UI.Xaml.Automation.AutomationProperties.GetSizeOfSet(item));
                    var presenter = (FrameworkElement)item.FindVisualChildByName("PART_LastItemContentPresenter");
                    Verify.AreEqual(i == 4 ? Visibility.Visible : Visibility.Collapsed, presenter.Visibility);
                }
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var item = (BreadcrumbBarItem)GetBreadcrumbRepeater(bar).TryGetElement(2);
                var button = (Button)item.FindVisualChildByName("PART_ItemButton");
                var peer = new ButtonAutomationPeer(button);
                ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
                Verify.AreEqual("Two", clickedItem);
                Verify.AreEqual(1, clickedIndex);
            });
        }

        [TestMethod]
        public void VerifyEmptyPathDoesNotCorruptRecycledItems()
        {
            BreadcrumbBar bar = null;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar { Width = 140 };
                SetFixedBreadcrumbItemWidth(bar);
                Content = bar;
            });

            foreach (int count in new[] { 1, 5 })
            {
                RunOnUIThread.Execute(() =>
                {
                    bar.ItemsSource = Enumerable.Range(0, count).Select(i => $"LongFolder{i}").ToArray();
                    Content.UpdateLayout();
                    var repeater = GetBreadcrumbRepeater(bar);
                    var oldItems = GetNormalBreadcrumbItems(repeater, count);
                    bar.ItemsSource = Array.Empty<string>();
                    Content.UpdateLayout();
                    Verify.IsNotNull(repeater.TryGetElement(0));
                    Verify.IsNull(repeater.TryGetElement(1));
                    bar.ItemsSource = new[] { "LongFolderX", "LongFolderY", "Current" };
                    Content.UpdateLayout();
                    Verify.IsFalse(oldItems.Contains((BreadcrumbBarItem)repeater.TryGetElement(0)));
                    var last = (BreadcrumbBarItem)repeater.TryGetElement(3);
                    Verify.AreEqual("Current", last.Content);
                    Verify.AreEqual(Visibility.Visible,
                        ((FrameworkElement)last.FindVisualChildByName("PART_LastItemContentPresenter")).Visibility);
                });
                IdleSynchronizer.Wait();
                OpenBreadcrumbOverflow(bar);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThan(GetBreadcrumbOverflow(bar).ItemsSourceView.Count, 0);
                });
                CloseBreadcrumbOverflow(bar);
            }
        }

        [TestMethod]
        public void VerifyRecycledItemsPreserveStyledContentTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='{Binding}'/>
                    </DataTemplate>");
                var style = new Style { TargetType = typeof(BreadcrumbBarItem) };
                style.Setters.Add(new Setter(ContentControl.ContentTemplateProperty, template));
                var bar = new BreadcrumbBar { Width = 800, ItemsSource = new[] { "A", "B", "C" } };
                bar.Resources.Add(typeof(BreadcrumbBarItem), style);
                Content = bar;
                Content.UpdateLayout();
                var repeater = GetBreadcrumbRepeater(bar);
                var originals = GetNormalBreadcrumbItems(repeater, 3);
                bar.ItemsSource = new[] { "D", "E", "F" };
                Content.UpdateLayout();
                VerifyNormalBreadcrumbReuse(repeater, originals, 3);
                foreach (var item in GetNormalBreadcrumbItems(repeater, 3))
                {
                    Verify.AreEqual(template, item.ContentTemplate);
                    Verify.AreEqual(DependencyProperty.UnsetValue, item.ReadLocalValue(ContentControl.ContentTemplateProperty));
                }
            });
        }

        [TestMethod]
        public void VerifyRecycledItemsReleaseFactoryContentTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='{Binding}'/>
                    </DataTemplate>");
                var bar = new BreadcrumbBar
                {
                    Width = 800,
                    ItemTemplate = template,
                    ItemsSource = new[] { "A", "B", "C" }
                };
                Content = bar;
                Content.UpdateLayout();
                var repeater = GetBreadcrumbRepeater(bar);
                var originals = GetNormalBreadcrumbItems(repeater, 3);
                bar.ItemsSource = new[] { "D", "E", "F" };
                Content.UpdateLayout();
                VerifyNormalBreadcrumbReuse(repeater, originals, 3);
                foreach (var item in originals) { Verify.AreEqual(template, item.ContentTemplate); }

                bar.ItemsSource = Array.Empty<string>();
                Content.UpdateLayout();
                var newTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='{Binding}' FontWeight='Bold'/>
                    </DataTemplate>");
                bar.ItemTemplate = newTemplate;
                bar.ItemsSource = new[] { "G", "H", "I" };
                Content.UpdateLayout();
                foreach (var item in GetNormalBreadcrumbItems(repeater, 3))
                {
                    Verify.IsFalse(originals.Contains(item), "Changing ItemTemplate must release the spare pool.");
                    Verify.AreEqual(newTemplate, item.ContentTemplate);
                }
            });
        }

        [TestMethod]
        public void VerifyNormalItemPoolIsBounded()
        {
            RunOnUIThread.Execute(() =>
            {
                var source = Enumerable.Range(0, 24).Select(i => $"Folder{i}").ToArray();
                var bar = new BreadcrumbBar { Width = 800, ItemsSource = source };
                Content = bar;
                Content.UpdateLayout();
                var repeater = GetBreadcrumbRepeater(bar);
                var originals = GetNormalBreadcrumbItems(repeater, source.Length);
                bar.ItemsSource = Array.Empty<string>();
                Content.UpdateLayout();
                bar.ItemsSource = source;
                Content.UpdateLayout();
                Verify.AreEqual(16, GetNormalBreadcrumbItems(repeater, source.Length).Count(item => originals.Contains(item)),
                    "Only sixteen normal containers should be retained after a source reset.");
                Verify.IsFalse(originals.Contains((BreadcrumbBarItem)repeater.TryGetElement(0)));

                originals = GetNormalBreadcrumbItems(repeater, source.Length);
                var layout = repeater.Layout;
                repeater.Layout = new StackLayout();
                repeater.Layout = layout;
                Content.UpdateLayout();
                Verify.AreEqual(16, GetNormalBreadcrumbItems(repeater, source.Length).Count(item => originals.Contains(item)),
                    "A repeater layout reset supplies a non-null owner and must use the same bound.");
                Verify.IsFalse(originals.Contains((BreadcrumbBarItem)repeater.TryGetElement(0)));
            });
        }

        [TestMethod]
        public void VerifyOverflowAfterPathChangesUsesButtonAndCorrectIndices()
        {
            BreadcrumbBar bar = null;
            int clickedIndex = -1;
            object clickedItem = null;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar
                {
                    Width = 140,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}'/>
                        </DataTemplate>")
                };
                SetFixedBreadcrumbItemWidth(bar);
                bar.ItemClicked += (sender, args) => { clickedIndex = args.Index; clickedItem = args.Item; };
                Content = bar;
                for (int swap = 0; swap < 4; ++swap)
                {
                    bar.ItemsSource = Enumerable.Range(0, 5 + swap % 2).Select(i => $"LongFolder{swap}-{i}").ToArray();
                    Content.UpdateLayout();
                }
            });
            IdleSynchronizer.Wait();
            OpenBreadcrumbOverflow(bar);
            int hiddenCount = 0;
            CloseBreadcrumbOverflow(bar, () =>
            {
                Verify.AreEqual(-1, clickedIndex, "The ellipsis button opens the flyout, not ItemClicked.");
                var dropdown = GetBreadcrumbOverflow(bar);
                hiddenCount = dropdown.ItemsSourceView.Count;
                Verify.IsGreaterThan(hiddenCount, 0);
                var source = (string[])bar.ItemsSource;
                for (int i = 0; i < hiddenCount; ++i)
                {
                    Verify.AreEqual(source[hiddenCount - i - 1], ((BreadcrumbBarItem)dropdown.TryGetElement(i)).Content);
                }
                var item = (BreadcrumbBarItem)dropdown.TryGetElement(0);
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
                var invoke = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(invoke);
                invoke.Invoke();
                Verify.AreEqual(hiddenCount - 1, clickedIndex);
                Verify.AreEqual(source[hiddenCount - 1], clickedItem);
            });
            RunOnUIThread.Execute(() =>
            {
                bar.Width = 500;
                Content.UpdateLayout();
            });
            OpenBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetBreadcrumbOverflow(bar).ItemsSourceView.Count < hiddenCount);
            });
            CloseBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                bar.Width = 900;
                for (int swap = 0; swap < 2; ++swap)
                {
                    bar.ItemsSource = Enumerable.Range(0, 6).Select(i => $"InlineFolder{swap}-{i}").ToArray();
                    Content.UpdateLayout();
                }
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var repeater = GetBreadcrumbRepeater(bar);
                var source = (string[])bar.ItemsSource;
                for (int i = 1; i < source.Length; ++i)
                {
                    clickedIndex = -1;
                    var item = (BreadcrumbBarItem)repeater.TryGetElement(i);
                    var button = (Button)item.FindVisualChildByName("PART_ItemButton");
                    var peer = new ButtonAutomationPeer(button);
                    ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
                    Verify.AreEqual(i - 1, clickedIndex);
                    Verify.AreEqual(source[i - 1], clickedItem);
                }
            });
        }

        [TestMethod]
        public void VerifySpareItemsAreReleasedOnUnloadAndTemplateChange()
        {
            foreach (bool changeTemplate in new[] { false, true })
            {
                BreadcrumbBar bar = null;
                var spareItems = new List<WeakReference>();
                RunOnUIThread.Execute(() =>
                {
                    bar = new BreadcrumbBar
                    {
                        Width = 800,
                        ItemsSource = Enumerable.Range(0, 12).Select(i => $"Folder{i}").ToArray()
                    };
                    Content = bar;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var repeater = GetBreadcrumbRepeater(bar);
                    var originals = GetNormalBreadcrumbItems(repeater, 12);
                    bar.ItemsSource = Enumerable.Range(0, 8).Select(i => $"Next{i}").ToArray();
                    Content.UpdateLayout();
                    originals.ExceptWith(GetNormalBreadcrumbItems(repeater, 8));
                    foreach (var item in originals) { spareItems.Add(new WeakReference(item)); }
                    Verify.IsGreaterThan(spareItems.Count, 0);

                    if (changeTemplate)
                    {
                        bar.Template = (ControlTemplate)XamlReader.Load(
                            @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                               xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                                <ItemsRepeater x:Name='PART_ItemsRepeater'/>
                            </ControlTemplate>");
                        Content.UpdateLayout();
                    }
                    else
                    {
                        Content = null;
                    }
                });
                for (int attempt = 0; attempt < 5; ++attempt)
                {
                    IdleSynchronizer.Wait();
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                }
                RunOnUIThread.Execute(() =>
                {
                    foreach (var item in spareItems)
                    {
                        Verify.IsFalse(item.IsAlive, "Spare containers must be released while the bar stays alive.");
                    }
                    Verify.IsNotNull(bar.ItemsSource);
                    Content = null;
                    bar = null;
                });
            }
        }

        [TestMethod]
        public void VerifyClearedItemTemplateDoesNotReachDropdown()
        {
            BreadcrumbBar bar = null;
            RunOnUIThread.Execute(() =>
            {
                bar = CreateTextBreadcrumb(new[] { "LongFolderA", "LongFolderB", "Current" });
                bar.Width = 140;
                SetFixedBreadcrumbItemWidth(bar);
                Content = bar;
                Content.UpdateLayout();
                bar.ItemsSource = new[] { "LongFolderC", "LongFolderD", "Current" };
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            OpenBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(((BreadcrumbBarItem)GetBreadcrumbOverflow(bar).TryGetElement(0)).ContentTemplate);
            });
            CloseBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                bar.ItemTemplate = null;
                bar.ItemsSource = new[] { "LongFolderE", "LongFolderF", "Current" };
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            OpenBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                var dropdown = GetBreadcrumbOverflow(bar);
                for (int i = 0; i < dropdown.ItemsSourceView.Count; ++i)
                {
                    Verify.IsNull(((BreadcrumbBarItem)dropdown.TryGetElement(i)).ContentTemplate,
                        "A fresh ellipsis factory must not retain a removed dropdown template.");
                }
            });
            CloseBreadcrumbOverflow(bar);
        }

        [TestMethod]
        public void VerifyRecycledBreadcrumbAndOverflowAreCollected()
        {
            BreadcrumbBar bar = null;
            var weak = new Dictionary<string, WeakReference>();
            var source = new ObservableCollection<string>(Enumerable.Range(0, 12).Select(i => $"LongFolder{i}"));
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar { Width = 140, ItemsSource = source };
                SetFixedBreadcrumbItemWidth(bar);
                Content = bar;
                Content.UpdateLayout();
                var repeater = GetBreadcrumbRepeater(bar);
                var layout = repeater.Layout;
                repeater.Layout = new StackLayout();
                repeater.Layout = layout;
                Content.UpdateLayout();
                weak.Add("bar", new WeakReference(bar));
                weak.Add("repeater", new WeakReference(repeater));
                weak.Add("factory", new WeakReference(repeater.ItemTemplate));
                foreach (var item in GetNormalBreadcrumbItems(repeater, 12))
                {
                    weak.Add($"normal {weak.Count}", new WeakReference(item));
                }
                for (int i = 0; i < 4; ++i) { source.RemoveAt(source.Count - 1); }
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                weak.Add("ellipsis", new WeakReference(GetBreadcrumbRepeater(bar).TryGetElement(0)));
            });
            OpenBreadcrumbOverflow(bar);
            int firstCount = 0;
            RunOnUIThread.Execute(() =>
            {
                var dropdown = GetBreadcrumbOverflow(bar);
                firstCount = dropdown.ItemsSourceView.Count;
                weak.Add("dropdown factory", new WeakReference(dropdown.ItemTemplate));
                weak.Add("dropdown repeater", new WeakReference(dropdown));
                foreach (var item in TestUtilities.FindDescendents<BreadcrumbBarItem>(dropdown))
                {
                    weak.Add($"dropdown {weak.Count}", new WeakReference(item));
                }
            });
            CloseBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                bar.Width = 500;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            OpenBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(weak["ellipsis"].Target, GetBreadcrumbRepeater(bar).TryGetElement(0),
                    "Resize without replacing ItemsSource must keep the same ellipsis.");
                Verify.IsTrue(GetBreadcrumbOverflow(bar).ItemsSourceView.Count < firstCount);
            });
            CloseBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() => { Content = null; bar = null; });
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                IdleSynchronizer.Wait();
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
            }
            RunOnUIThread.Execute(() =>
            {
                foreach (var entry in weak) { Verify.IsFalse(entry.Value.IsAlive, $"{entry.Key} must be collected."); }
            });
            GC.KeepAlive(source);
        }

        [TestMethod]
        public void VerifyBreadcrumbBarItemsFromSourceAreUsed()
        {
            BreadcrumbBar bar = null;
            BreadcrumbBar secondBar = null;
            BreadcrumbBarItem home = null;
            BreadcrumbBarItem documents = null;
            ObservableCollection<object> source = null;
            object clickedItem = null;
            int clickedIndex = -1;
            bool canContinue = false;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar { Width = 800 };
                bar.ItemClicked += (sender, args) => { clickedItem = args.Item; clickedIndex = args.Index; };
                secondBar = new BreadcrumbBar { Width = 800 };
                var panel = new StackPanel();
                panel.Children.Add(bar);
                panel.Children.Add(secondBar);
                Content = panel;
                Content.UpdateLayout();

                home = new BreadcrumbBarItem { Content = "Home" };
                documents = new BreadcrumbBarItem { Content = "Documents" };
                canContinue = GetItemFromFactory(GetBreadcrumbRepeater(bar), home) == home;
                Verify.IsTrue(canContinue, "The bar should use the item from the source.");
                if (canContinue)
                {
                    source = new ObservableCollection<object> { home, documents };
                    bar.ItemsSource = source;
                    Content.UpdateLayout();
                }
            });
            if (!canContinue) { return; }
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyShownBreadcrumb(bar, 1, "Home", false /* isLast */, home);
                VerifyShownBreadcrumb(bar, 2, "Documents", true /* isLast */, documents);
                InvokeBreadcrumbBarItem(home);
                Verify.AreEqual("Home", clickedItem);
                Verify.AreEqual(0, clickedIndex);

                // An item gets a follower, leaves the path and comes back.
                source.Add("Pictures");
                Content.UpdateLayout();
                VerifyShownBreadcrumb(bar, 2, "Documents", false /* isLast */, documents);
                VerifyShownBreadcrumb(bar, 3, "Pictures", true /* isLast */);
                source.RemoveAt(2);
                source.RemoveAt(1);
                Content.UpdateLayout();
                VerifyShownBreadcrumb(bar, 1, "Home", true /* isLast */, home);
                source.Add(documents);
                Content.UpdateLayout();
                VerifyShownBreadcrumb(bar, 1, "Home", false /* isLast */, home);
                VerifyShownBreadcrumb(bar, 2, "Documents", true /* isLast */, documents);

                // The same item twice in a path.
                source.Add(home);
                Content.UpdateLayout();
                VerifyShownBreadcrumb(bar, 1, "Home", false /* isLast */);
                VerifyShownBreadcrumb(bar, 3, "Home", true /* isLast */);
                source.RemoveAt(2);
                Content.UpdateLayout();

                // The first bar keeps the items, so the second one has to show the same path with others.
                secondBar.ItemsSource = source;
                Content.UpdateLayout();
                VerifyShownBreadcrumb(secondBar, 1, "Home", false /* isLast */);
                VerifyShownBreadcrumb(secondBar, 2, "Documents", true /* isLast */);

                bar.Template = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <ItemsRepeater x:Name='PART_ItemsRepeater'/>
                    </ControlTemplate>");
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyShownBreadcrumb(bar, 1, "Home", false /* isLast */, home);
                VerifyShownBreadcrumb(bar, 2, "Documents", true /* isLast */, documents);
            });
        }

        [TestMethod]
        public void VerifyBreadcrumbBarItemsFromSourceInOverflow()
        {
            BreadcrumbBar bar = null;
            BreadcrumbBarItem[] items = null;
            object clickedItem = null;
            int clickedIndex = -1;
            bool canContinue = false;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar
                {
                    Width = 140,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}'/>
                        </DataTemplate>")
                };
                SetFixedBreadcrumbItemWidth(bar);
                bar.ItemClicked += (sender, args) => { clickedItem = args.Item; clickedIndex = args.Index; };
                Content = bar;
                Content.UpdateLayout();

                items = new[] { "Home", "Documents", "Pictures", "Vacation" }.Select(text => new BreadcrumbBarItem { Content = text }).ToArray();
                items[1].IsEnabled = false;
                items[2].ContentTemplate = (DataTemplate)bar.ItemTemplate;
                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(items[2], "Pictures folder");
                canContinue = GetItemFromFactory(GetBreadcrumbRepeater(bar), items[0]) == items[0];
                Verify.IsTrue(canContinue, "The bar should use the item from the source.");
                if (canContinue)
                {
                    bar.ItemsSource = new List<object>(items);
                    Content.UpdateLayout();
                }
            });
            if (!canContinue) { return; }
            IdleSynchronizer.Wait();

            // The second time, the drop-down recycles the items of the first time.
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                OpenBreadcrumbOverflow(bar);
                CloseBreadcrumbOverflow(bar, () =>
                {
                    var dropdown = GetBreadcrumbOverflow(bar);
                    Verify.AreEqual(3, dropdown.ItemsSourceView.Count);
                    for (int i = 0; i < 3; ++i)
                    {
                        var item = (BreadcrumbBarItem)dropdown.TryGetElement(i);
                        Verify.AreEqual(items[2 - i].Content, GetShownText(item, "PART_EllipsisDropDownItemContentPresenter"));
                        Verify.AreEqual(items[2 - i].IsEnabled, item.IsEnabled);
                        Verify.AreEqual(items[2 - i].ContentTemplate, item.ContentTemplate);
                        Verify.AreEqual(Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(items[2 - i]),
                            Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(item));
                        Verify.AreEqual(items[2 - i], GetBreadcrumbRepeater(bar).TryGetElement(3 - i), "The item should stay in the bar.");
                    }
                    clickedItem = null;
                    InvokeBreadcrumbBarItem((BreadcrumbBarItem)dropdown.TryGetElement(2));
                    Verify.AreEqual("Home", clickedItem);
                    Verify.AreEqual(0, clickedIndex);
                });
            }

            // The bar and the drop-down share the items that the drop-down gave back to the item template.
            RunOnUIThread.Execute(() =>
            {
                bar.ItemsSource = new[] { "One", "Two", "Three", "Four" };
                Content.UpdateLayout();
                foreach (var item in GetNormalBreadcrumbItems(GetBreadcrumbRepeater(bar), 4))
                {
                    Verify.AreEqual(bar.ItemTemplate, item.ContentTemplate, "An item that stood for another one must not come back.");
                }
            });
        }

        [TestMethod]
        public void VerifyBreadcrumbBarItemWithElementAsContent()
        {
            BreadcrumbBar bar = null;
            BreadcrumbBarItem documents = null;
            TextBlock documentsText = null;
            object clickedItem = null;
            int clickedIndex = -1;
            bool canContinue = false;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar { Width = 800 };
                SetFixedBreadcrumbItemWidth(bar);
                bar.ItemClicked += (sender, args) => { clickedItem = args.Item; clickedIndex = args.Index; };
                Content = bar;
                Content.UpdateLayout();

                documentsText = new TextBlock { Text = "Documents" };
                documents = new BreadcrumbBarItem { Content = documentsText };
                canContinue = GetItemFromFactory(GetBreadcrumbRepeater(bar), documents) == documents;
                Verify.IsTrue(canContinue, "The bar should use the item from the source.");
                if (canContinue)
                {
                    // The last item shows its content in another part than the others, and an element can only be in one.
                    var source = new ObservableCollection<object> { "Home", documents };
                    bar.ItemsSource = source;
                    Content.UpdateLayout();
                    VerifyShownBreadcrumb(bar, 2, "Documents", true /* isLast */, documents);
                    source.Add("Pictures");
                    Content.UpdateLayout();
                    VerifyShownBreadcrumb(bar, 2, "Documents", false /* isLast */, documents);
                    source.RemoveAt(2);
                    Content.UpdateLayout();
                    VerifyShownBreadcrumb(bar, 2, "Documents", true /* isLast */, documents);
                    source.Add("Pictures");
                    bar.Width = 140;
                    Content.UpdateLayout();
                }
            });
            if (!canContinue) { return; }
            IdleSynchronizer.Wait();
            OpenBreadcrumbOverflow(bar);
            CloseBreadcrumbOverflow(bar, () =>
            {
                var item = (BreadcrumbBarItem)GetBreadcrumbOverflow(bar).TryGetElement(0);
                Verify.AreEqual("Documents", GetShownText(item, "PART_EllipsisDropDownItemContentPresenter"));
                InvokeBreadcrumbBarItem(item);
                Verify.AreEqual(documentsText, clickedItem);
                Verify.AreEqual(1, clickedIndex);
                Verify.AreEqual(documentsText, documents.Content);
            });
        }

        [TestMethod]
        public void VerifyElementsFromSource()
        {
            foreach (bool useItemTemplate in new[] { false, true })
            {
                BreadcrumbBar bar = null;
                FrameworkElement[] elements = null;
                object clickedItem = null;
                int clickedIndex = -1;
                bool canContinue = false;
                RunOnUIThread.Execute(() =>
                {
                    bar = new BreadcrumbBar { Width = 140 };
                    if (useItemTemplate)
                    {
                        bar.ItemTemplate = (DataTemplate)XamlReader.Load(
                            @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                                <controls:BreadcrumbBarItem/>
                            </DataTemplate>");
                    }
                    SetFixedBreadcrumbItemWidth(bar);
                    bar.ItemClicked += (sender, args) => { clickedItem = args.Item; clickedIndex = args.Index; };
                    elements = new FrameworkElement[]
                    {
                        new TextBlock { Text = "Home" },
                        new StackPanel { Children = { new SymbolIcon(Symbol.Folder), new TextBlock { Text = "Documents" } } },
                        new TextBlock { Text = "Pictures" }
                    };
                    try
                    {
                        Content = bar;
                        bar.ItemsSource = new List<object>(elements);
                        Content.UpdateLayout();
                        // The bar makes new items for a new path, as it also does when it's loaded.
                        bar.ItemsSource = new List<object>(elements);
                        Content.UpdateLayout();
                        canContinue = true;
                    }
                    catch (Exception e)
                    {
                        Content = null;
                        Verify.Fail($"The bar should show the elements again. ItemTemplate: {useItemTemplate}. {e.Message}");
                    }
                });
                if (!canContinue) { continue; }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    VerifyShownBreadcrumb(bar, 3, "Pictures", true /* isLast */);
                    var dropdown = (ItemsRepeater)GetBreadcrumbFlyout(bar).Content;
                    canContinue = GetItemFromFactory(dropdown, elements[0]) != null;
                    Verify.IsTrue(canContinue, "The drop-down should have an item for the element.");
                });
                if (!canContinue) { continue; }
                OpenBreadcrumbOverflow(bar);
                CloseBreadcrumbOverflow(bar, () =>
                {
                    var dropdown = GetBreadcrumbOverflow(bar);
                    Verify.AreEqual("Documents", GetShownText((BreadcrumbBarItem)dropdown.TryGetElement(0), "PART_EllipsisDropDownItemContentPresenter"));
                    var item = (BreadcrumbBarItem)dropdown.TryGetElement(1);
                    Verify.AreEqual("Home", GetShownText(item, "PART_EllipsisDropDownItemContentPresenter"));
                    InvokeBreadcrumbBarItem(item);
                    Verify.AreEqual(elements[0], clickedItem);
                    Verify.AreEqual(0, clickedIndex);
                });
            }
        }

        [TestMethod]
        public void VerifyDropDownShowsNoCollapsedText()
        {
            BreadcrumbBar bar = null;
            FrameworkElement[] elements = null;
            bool canContinue = false;
            RunOnUIThread.Execute(() =>
            {
                bar = new BreadcrumbBar { Width = 140 };
                SetFixedBreadcrumbItemWidth(bar);
                elements = new FrameworkElement[]
                {
                    new TextBlock { Text = "Home", Visibility = Visibility.Collapsed },
                    new StackPanel
                    {
                        Children =
                        {
                            new StackPanel { Visibility = Visibility.Collapsed, Children = { new TextBlock { Text = "Details" } } },
                            new TextBlock { Text = "Badge", Visibility = Visibility.Collapsed },
                            new TextBlock { Text = "Documents" }
                        }
                    },
                    new TextBlock { Text = "Pictures" }
                };
                Content = bar;
                Content.UpdateLayout();
                bar.ItemsSource = new List<object>(elements);
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var dropdown = (ItemsRepeater)GetBreadcrumbFlyout(bar).Content;
                canContinue = GetItemFromFactory(dropdown, elements[0]) != null;
                Verify.IsTrue(canContinue, "The drop-down should have an item for the element.");
            });
            if (!canContinue) { return; }
            OpenBreadcrumbOverflow(bar);
            RunOnUIThread.Execute(() =>
            {
                var dropdown = GetBreadcrumbOverflow(bar);
                Verify.AreEqual("Documents", GetShownText((BreadcrumbBarItem)dropdown.TryGetElement(0), "PART_EllipsisDropDownItemContentPresenter"));
                var hidden = GetShownText((BreadcrumbBarItem)dropdown.TryGetElement(1), "PART_EllipsisDropDownItemContentPresenter");
                Verify.IsTrue(string.IsNullOrEmpty(hidden), $"A collapsed element has no text to show, not '{hidden}'.");
            });
            CloseBreadcrumbOverflow(bar);
        }

        [TestMethod]
        public void VerifyBreadcrumbBarItemKeepsBindingOfContent()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var mode in new[] { Microsoft.UI.Xaml.Data.BindingMode.OneWay, Microsoft.UI.Xaml.Data.BindingMode.TwoWay })
                {
                    var bar = new BreadcrumbBar { Width = 800 };
                    Content = bar;
                    Content.UpdateLayout();

                    var model = new Border { DataContext = new TextBlock { Text = "Documents" } };
                    var documents = new BreadcrumbBarItem();
                    documents.SetBinding(ContentControl.ContentProperty,
                        new Microsoft.UI.Xaml.Data.Binding { Source = model, Path = new PropertyPath("DataContext"), Mode = mode });
                    bool canContinue = GetItemFromFactory(GetBreadcrumbRepeater(bar), documents) == documents;
                    Verify.IsTrue(canContinue, "The bar should use the item from the source.");
                    if (!canContinue) { return; }

                    var source = new ObservableCollection<object> { "Home", documents };
                    bar.ItemsSource = source;
                    Content.UpdateLayout();
                    int nullsWritten = 0;
                    model.RegisterPropertyChangedCallback(FrameworkElement.DataContextProperty,
                        (sender, property) => { if (model.DataContext == null) { ++nullsWritten; } });

                    // A new path drops the item and takes it again.
                    source.Add("Pictures");
                    Content.UpdateLayout();
                    model.DataContext = new TextBlock { Text = "Files" };
                    Content.UpdateLayout();
                    VerifyShownBreadcrumb(bar, 2, "Files", false /* isLast */, documents);
                    source.RemoveAt(2);
                    Content.UpdateLayout();
                    VerifyShownBreadcrumb(bar, 2, "Files", true /* isLast */, documents);
                    Verify.AreEqual(0, nullsWritten, $"The binding must not write null to its source. Mode: {mode}.");
                }
            });
        }

        // Asks the factory of a list for the item of an entry before a layout does: with an item that has itself as its
        // content a layout never ends, and an exception in the layout of a flyout ends the test app.
        private static BreadcrumbBarItem GetItemFromFactory(ItemsRepeater repeater, object entry)
        {
            BreadcrumbBarItem item = null;
            try
            {
                item = ((IElementFactory)repeater.ItemTemplate).GetElement(
                    new ElementFactoryGetArgs { Data = entry, Parent = repeater }) as BreadcrumbBarItem;
            }
            catch (Exception e)
            {
                Verify.Fail($"The list can't make an item for its entry: {e.Message}");
            }

            if (item != null && item.Content is BreadcrumbBarItem)
            {
                item.Content = null;
                item = null;
                Verify.Fail("The item must not get itself as its content.");
            }
            return item;
        }

        private static void InvokeBreadcrumbBarItem(BreadcrumbBarItem item)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
            ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
        }

        private static string GetShownText(BreadcrumbBarItem item, string presenterName)
        {
            var presenter = item.FindVisualChildByName(presenterName);
            Verify.IsNotNull(presenter);
            return presenter == null ? null : TestUtilities.FindDescendents<TextBlock>(presenter).FirstOrDefault()?.Text;
        }

        private static void VerifyShownBreadcrumb(BreadcrumbBar bar, int index, string text, bool isLast, BreadcrumbBarItem itemFromSource = null)
        {
            var item = GetBreadcrumbRepeater(bar).TryGetElement(index) as BreadcrumbBarItem;
            Verify.IsNotNull(item);
            if (item == null) { return; }
            if (itemFromSource != null)
            {
                Verify.AreEqual(itemFromSource, item, "The bar should use the item from the source.");
            }
            Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(item).Width, 0.0);
            Verify.AreEqual(isLast ? Visibility.Visible : Visibility.Collapsed,
                item.FindVisualChildByName("PART_LastItemContentPresenter").Visibility);
            Verify.AreEqual(text, GetShownText(item, isLast ? "PART_LastItemContentPresenter" : "PART_ItemContentPresenter"));
        }

        private static ItemsRepeater GetBreadcrumbRepeater(BreadcrumbBar bar)
        {
            var repeater = bar.FindVisualChildByName("PART_ItemsRepeater") as ItemsRepeater;
            Verify.IsNotNull(repeater);
            return repeater;
        }

        private static HashSet<BreadcrumbBarItem> GetNormalBreadcrumbItems(ItemsRepeater repeater, int count)
        {
            var items = new HashSet<BreadcrumbBarItem>();
            for (int i = 1; i <= count; ++i)
            {
                var item = repeater.TryGetElement(i) as BreadcrumbBarItem;
                Verify.IsNotNull(item);
                items.Add(item);
            }
            return items;
        }

        private static void VerifyNormalBreadcrumbReuse(ItemsRepeater repeater, HashSet<BreadcrumbBarItem> originals, int count)
        {
            foreach (var item in GetNormalBreadcrumbItems(repeater, count))
            {
                Verify.IsTrue(originals.Contains(item), "Normal segments must reuse the original containers.");
            }
        }

        private static void SetFixedBreadcrumbItemWidth(BreadcrumbBar bar)
        {
            var style = new Style { TargetType = typeof(BreadcrumbBarItem) };
            style.Setters.Add(new Setter(FrameworkElement.WidthProperty, 100.0));
            bar.Resources.Add(typeof(BreadcrumbBarItem), style);
        }

        private static Flyout GetBreadcrumbFlyout(BreadcrumbBar bar)
        {
            var ellipsis = (BreadcrumbBarItem)GetBreadcrumbRepeater(bar).TryGetElement(0);
            var layoutRoot = ellipsis.FindVisualChildByName("PART_LayoutRoot") as FrameworkElement;
            Verify.IsNotNull(layoutRoot);
            var flyout = layoutRoot.Resources["PART_EllipsisFlyout"] as Flyout;
            Verify.IsNotNull(flyout);
            return flyout;
        }

        private static void OpenBreadcrumbOverflow(BreadcrumbBar bar)
        {
            using (var opened = new AutoResetEvent(false))
            {
                Flyout flyout = null;
                EventHandler<object> handler = (sender, args) => opened.Set();
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        flyout = GetBreadcrumbFlyout(bar);
                        flyout.Opened += handler;
                        var ellipsis = (BreadcrumbBarItem)GetBreadcrumbRepeater(bar).TryGetElement(0);
                        Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ellipsis).Width, 0.0,
                            "The ellipsis must be arranged before invoking overflow.");
                        var button = (Button)ellipsis.FindVisualChildByName("PART_ItemButton");
                        Verify.IsNotNull(button);
                        var peer = new ButtonAutomationPeer(button);
                        var invoke = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                        Verify.IsNotNull(invoke);
                        invoke.Invoke();
                    });
                    Verify.IsTrue(opened.WaitOne(DefaultWaitTimeInMS), "The ellipsis button must open its overflow flyout.");
                }
                finally
                {
                    RunOnUIThread.Execute(() => { if (flyout != null) { flyout.Opened -= handler; } });
                }
            }
            IdleSynchronizer.Wait();
        }

        private static ItemsRepeater GetBreadcrumbOverflow(BreadcrumbBar bar)
        {
            var flyout = GetBreadcrumbFlyout(bar);
            Verify.IsTrue(flyout.IsOpen, "The breadcrumb overflow flyout must be open before reading its items.");
            var repeater = flyout.Content as ItemsRepeater;
            Verify.IsNotNull(repeater);
            return repeater;
        }

        private static void CloseBreadcrumbOverflow(BreadcrumbBar bar, Action close = null)
        {
            using (var closed = new AutoResetEvent(false))
            {
                Flyout flyout = null;
                EventHandler<object> handler = (sender, args) => closed.Set();
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        flyout = GetBreadcrumbFlyout(bar);
                        flyout.Closed += handler;
                        if (close != null) { close(); }
                        else { flyout.Hide(); }
                    });
                    // Popup.IsOpen becomes false before FlyoutBase finishes closing.
                    Verify.IsTrue(closed.WaitOne(DefaultWaitTimeInMS), "The overflow flyout must finish closing.");
                }
                finally
                {
                    RunOnUIThread.Execute(() => { if (flyout != null) { flyout.Closed -= handler; } });
                }
            }
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyFlowDirectionChangeAfterItemsSourceChangeDoesNotCrash()
        {
            const string ltrChevron = "\uE974";
            const string rtlChevron = "\uE973";

            static void VerifyRealizedItemsFlowDirection(
                ItemsRepeater repeater,
                int itemCount,
                FlowDirection expectedFlowDirection)
            {
                string expectedChevron = expectedFlowDirection == FlowDirection.RightToLeft ? rtlChevron : ltrChevron;
                for (int i = 0; i <= itemCount; ++i)
                {
                    var item = repeater.TryGetElement(i) as BreadcrumbBarItem;
                    Verify.IsNotNull(item, $"BreadcrumbBarItem at index {i} should be realized.");
                    Verify.AreEqual(expectedFlowDirection, item.FlowDirection, $"Item {i} should inherit {expectedFlowDirection}.");
                    Verify.AreEqual(
                        DependencyProperty.UnsetValue,
                        item.ReadLocalValue(FrameworkElement.FlowDirectionProperty),
                        $"Item {i} should not have a local FlowDirection override stamped by BreadcrumbBar.");

                    if (i < itemCount)
                    {
                        var chevron = item.FindVisualChildByName("PART_ChevronTextBlock") as TextBlock;
                        Verify.IsNotNull(chevron, $"Item {i} should contain PART_ChevronTextBlock.");
                        Verify.AreEqual(expectedChevron, chevron.Text, $"Item {i} chevron glyph should match {expectedFlowDirection}.");
                    }
                }
            }

            Grid host = null;
            BreadcrumbBar bar = null;
            ItemsRepeater repeater = null;
            ObservableCollection<string> observableItems = null;

            RunOnUIThread.Execute(() =>
            {
                host = new Grid();
                bar = new BreadcrumbBar
                {
                    ItemsSource = new[] { "Settings", "General", "Language" }
                };
                host.Children.Add(bar);

                Content = host;
                Content.UpdateLayout();

                repeater = (ItemsRepeater)bar.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(repeater);
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.LeftToRight);
            });

            IdleSynchronizer.Wait();

            // Case 1: Exact #12938 repro - replace ItemsSource and flip ancestor FlowDirection before layout.
            RunOnUIThread.Execute(() =>
            {
                bar.ItemsSource = new[] { "\u0627\u0644\u0625\u0639\u062F\u0627\u062F\u0627\u062A", "\u0639\u0627\u0645", "\u0627\u0644\u0644\u063A\u0629" };
                host.FlowDirection = FlowDirection.RightToLeft;
                Content.UpdateLayout();

                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.RightToLeft);
            });

            IdleSynchronizer.Wait();

            // Case 2: Direct BreadcrumbBar.FlowDirection flip right after ItemsSource replacement,
            // followed by ClearValue restoring ancestor inheritance.
            RunOnUIThread.Execute(() =>
            {
                host.FlowDirection = FlowDirection.LeftToRight;
                bar.ItemsSource = new[] { "Home", "Docs", "API" };
                bar.FlowDirection = FlowDirection.RightToLeft;
                Content.UpdateLayout();

                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.RightToLeft);

                bar.ClearValue(FrameworkElement.FlowDirectionProperty);
                Verify.AreEqual(FlowDirection.LeftToRight, bar.FlowDirection, "Clearing local FlowDirection should inherit host FlowDirection.");
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.LeftToRight);
            });

            IdleSynchronizer.Wait();

            // Case 3: ObservableCollection mutation (Clear/Add) followed immediately by ancestor FlowDirection flip before layout.
            RunOnUIThread.Execute(() =>
            {
                observableItems = new ObservableCollection<string> { "One", "Two", "Three" };
                bar.ItemsSource = observableItems;
                Content.UpdateLayout();

                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.LeftToRight);

                observableItems.Clear();
                observableItems.Add("Alpha");
                observableItems.Add("Beta");
                observableItems.Add("Gamma");
                host.FlowDirection = FlowDirection.RightToLeft;
                Content.UpdateLayout();

                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.RightToLeft);
            });

            IdleSynchronizer.Wait();

            // Case 4: Live realized items (inline + ellipsis) flipping LTR <-> RTL via both ancestor host
            // and direct BreadcrumbBar.FlowDirection without changing ItemsSource.
            RunOnUIThread.Execute(() =>
            {
                host.FlowDirection = FlowDirection.LeftToRight;
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.LeftToRight);

                host.FlowDirection = FlowDirection.RightToLeft;
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.RightToLeft);

                host.FlowDirection = FlowDirection.LeftToRight;
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.LeftToRight);

                bar.FlowDirection = FlowDirection.RightToLeft;
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.RightToLeft);

                bar.FlowDirection = FlowDirection.LeftToRight;
                VerifyRealizedItemsFlowDirection(repeater, 3, FlowDirection.LeftToRight);

                bar.ClearValue(FrameworkElement.FlowDirectionProperty);
            });

            IdleSynchronizer.Wait();

            // Case 5: Custom ItemTemplate with an explicit item-level FlowDirection should not be clobbered
            // when an ancestor's FlowDirection changes.
            RunOnUIThread.Execute(() =>
            {
                bar.ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                    xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <controls:BreadcrumbBarItem FlowDirection='LeftToRight'>
                            <TextBlock Text='{Binding}'/>
                        </controls:BreadcrumbBarItem>
                    </DataTemplate>");
                bar.ItemsSource = new[] { "Path", "SubPath", "File" };
                Content.UpdateLayout();

                host.FlowDirection = FlowDirection.RightToLeft;
                Content.UpdateLayout();

                var item1 = repeater.TryGetElement(1) as BreadcrumbBarItem;
                Verify.IsNotNull(item1);
                Verify.AreEqual(FlowDirection.LeftToRight, item1.FlowDirection,
                    "Explicit local FlowDirection on a BreadcrumbBarItem must be preserved.");
                var chevron1 = item1.FindVisualChildByName("PART_ChevronTextBlock") as TextBlock;
                Verify.IsNotNull(chevron1);
                Verify.AreEqual(ltrChevron, chevron1.Text);
            });

            IdleSynchronizer.Wait();

            // Case 6: Initial RightToLeft set before entering the visual tree / template application.
            RunOnUIThread.Execute(() =>
            {
                var rtlHost = new Grid { FlowDirection = FlowDirection.RightToLeft };
                var rtlBar = new BreadcrumbBar
                {
                    ItemsSource = new[] { "Root", "Child", "Leaf" }
                };
                rtlHost.Children.Add(rtlBar);
                Content = rtlHost;
                Content.UpdateLayout();

                var rtlRepeater = (ItemsRepeater)rtlBar.FindVisualChildByName("PART_ItemsRepeater");
                Verify.IsNotNull(rtlRepeater);
                VerifyRealizedItemsFlowDirection(rtlRepeater, 3, FlowDirection.RightToLeft);
            });
        }
    }
}
