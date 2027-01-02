// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ExpanderTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("BVT", "True")]
        public void ExpanderAutomationPeerTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                             xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                             xmlns:controls='using:Microsoft.UI.Xaml.Controls'> 
                             <controls:Expander x:Name ='ExpandedExpander' AutomationProperties.Name='ExpandedExpander' IsExpanded='True' Margin='12' HorizontalAlignment='Left'>
                                <controls:Expander.Header>
                                    <Grid>
                                        <Grid.ColumnDefinitions>
                                            <ColumnDefinition />
                                            <ColumnDefinition Width='80'/>
                                        </Grid.ColumnDefinitions>
                                        <StackPanel Margin='0,14,0,16'>
                                            <TextBlock AutomationProperties.Name='test' Text='This expander is expanded by default.'  Margin='0,0,0,4' />
                                            <TextBlock Text='This is the second line of text.' />
                                        </StackPanel>
                                        <ToggleSwitch Grid.Column='1'/>
                                    </Grid>
                                </controls:Expander.Header>
                                <Button AutomationProperties.AutomationId = 'ExpandedExpanderContent'> Content </Button>
                             </controls:Expander>
                                    </StackPanel>");

                Content = root;
                Content.UpdateLayout();

                var expander = VisualTreeHelper.GetChild(root, 0) as Expander;

                expander.IsExpanded = true;
                Content.UpdateLayout();

                var grid = VisualTreeHelper.GetChild(expander, 0);
                var toggleButton = VisualTreeHelper.GetChild(grid, 0);
                var toggleButtonGrid = VisualTreeHelper.GetChild(toggleButton, 0);
                var contentPresenter = VisualTreeHelper.GetChild(toggleButtonGrid, 0);
                var grid2 = VisualTreeHelper.GetChild(contentPresenter, 0);
                var stackPanel = VisualTreeHelper.GetChild(grid2, 0);
                var textBlock1 = VisualTreeHelper.GetChild(stackPanel, 0) as TextBlock;
                var textBlock2 = VisualTreeHelper.GetChild(stackPanel, 1) as TextBlock;
                var toggleSwitch = VisualTreeHelper.GetChild(grid2, 1) as ToggleSwitch;

                var border = VisualTreeHelper.GetChild(grid, 1);
                var expanderContentBorder = VisualTreeHelper.GetChild(border, 0);
                var expanderContentContentPresenter = VisualTreeHelper.GetChild(expanderContentBorder, 0);
                var button = VisualTreeHelper.GetChild(expanderContentContentPresenter, 0) as Button;

                Verify.AreEqual("ExpandedExpander", AutomationProperties.GetName(expander));

                // Verify ExpandedExpander header content are included in the accessibility tree
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(textBlock1), AccessibilityView.Content);
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(textBlock2), AccessibilityView.Content);
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(toggleSwitch), AccessibilityView.Content);

                // Verify ExpandedExpander content is included in the accessibility tree
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(button), AccessibilityView.Content);

                expander.IsExpanded = false;
                Content.UpdateLayout();

                // Verify ExpandedExpander content is not included in the accessibility tree and not readable once collapsed
                Verify.AreNotEqual(AutomationProperties.GetAccessibilityView(button), AccessibilityView.Raw);
            });
        }

        [TestMethod]
        [TestProperty("Description", "An Expander is named after the header it has now, unless the app gives it a name or a label.")]
        public void NameFollowsHeader()
        {
            RunOnUIThread.Execute(() =>
            {
                var headerText = new TextBlock() { Text = "Keyboards" };
                var label = new TextBlock() { Text = "Label from the app" };

                var withString = CreateExpander("Printers");
                var withTextBlock = CreateExpander(headerText);
                var withLateHeader = CreateExpander(null);
                var withName = CreateExpander("Printers");
                AutomationProperties.SetName(withName, "Name from the app");
                var withLabel = CreateExpander("Printers");
                AutomationProperties.SetLabeledBy(withLabel, label);
                var withBoundName = CreateExpander("Printers");
                withBoundName.SetBinding(AutomationProperties.NameProperty, new Binding());

                var root = new StackPanel();
                foreach (var element in new UIElement[] { label, withString, withTextBlock, withLateHeader, withName, withLabel, withBoundName })
                {
                    root.Children.Add(element);
                }
                Content = root;
                Content.UpdateLayout();

                Verify.AreEqual("Printers", GetName(withString), "The header is the name.");
                withString.Header = "Scanners";
                Verify.AreEqual("Scanners", GetName(withString), "The name follows the header.");
                AutomationProperties.SetName(withString, "Name from the app");
                Verify.AreEqual("Name from the app", GetName(withString), "A name from the app wins.");
                withString.ClearValue(AutomationProperties.NameProperty);
                Verify.AreEqual("Scanners", GetName(withString), "The header is the name again when the app takes its name away.");

                Verify.AreEqual("Keyboards", GetName(withTextBlock), "The text of a TextBlock in the header is the name.");
                headerText.Text = "Mice";
                Verify.AreEqual("Mice", GetName(withTextBlock), "The name follows the text of a TextBlock in the header.");
                headerText.Text = "";
                Verify.AreEqual("Content", GetName(withTextBlock), "When the header has no text any more, the text of the content is the name.");

                Verify.AreEqual("Content", GetName(withLateHeader), "Without a header, the text of the content is the name.");
                withLateHeader.Header = "Monitors";
                Verify.AreEqual("Monitors", GetName(withLateHeader), "A header that comes after loading is the name.");

                withName.Header = "Scanners";
                Verify.AreEqual("Name from the app", GetName(withName), "A name from the app stays when the header changes.");

                Verify.AreEqual("Label from the app", GetName(withLabel), "A label from the app wins.");

                Verify.AreEqual("Printers", GetName(withBoundName), "The header is the name as long as the app's binding has no data.");
                withBoundName.Header = "Scanners";
                Verify.AreEqual("Scanners", GetName(withBoundName), "The name follows the header as long as the app's binding has no data.");
                withBoundName.DataContext = "Name from the data";
                Verify.AreEqual("Name from the data", GetName(withBoundName), "The app's binding still gives the name when its data arrives.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A name or a label that the app gives an Expander later replaces the name from the header, and stays when the header changes.")]
        public void NameFromAppReplacesNameFromHeader()
        {
            RunOnUIThread.Execute(() =>
            {
                var label = new TextBlock() { Text = "Label from the app" };
                var withName = CreateExpander("Printers");
                var withLabel = CreateExpander("Printers");

                var root = new StackPanel();
                root.Children.Add(label);
                root.Children.Add(withName);
                root.Children.Add(withLabel);
                Content = root;
                Content.UpdateLayout();

                AutomationProperties.SetName(withName, "Printers");
                withName.Header = "Scanners";
                Verify.AreEqual("Printers", GetName(withName), "A name from the app stays, also when it has the words of the old header.");

                AutomationProperties.SetLabeledBy(withLabel, label);
                Verify.AreEqual("Label from the app", GetName(withLabel), "A label from the app wins, also when it comes later.");
                withLabel.Header = "Scanners";
                Verify.AreEqual("Label from the app", GetName(withLabel), "A label from the app stays when the header changes.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The question for the name of an Expander ends when the button in its template, or the Expander itself, has the Expander as its label.")]
        public void NameIsFoundWhenLabelIsExpanderItself()
        {
            RunOnUIThread.Execute(() =>
            {
                var withLabeledButton = CreateExpander("Printers");
                withLabeledButton.Template = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                       xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                       TargetType='controls:Expander'>
                        <ToggleButton x:Name='ExpanderHeader' Content='{TemplateBinding Header}'
                                      AutomationProperties.LabeledBy='{Binding RelativeSource={RelativeSource TemplatedParent}}'/>
                      </ControlTemplate>");
                var withItselfAsLabel = CreateExpander("Printers");
                AutomationProperties.SetLabeledBy(withItselfAsLabel, withItselfAsLabel);

                var root = new StackPanel();
                root.Children.Add(withLabeledButton);
                root.Children.Add(withItselfAsLabel);
                Content = root;
                Content.UpdateLayout();

                Verify.AreEqual("Content", GetName(withLabeledButton), "The button asks the Expander, so the text of the content is the name.");
                Verify.AreEqual("Printers", GetName(withItselfAsLabel), "The Expander asks itself, so the header is the name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "An Expander that an ItemsRepeater reuses for another item is named after the header of that item.")]
        public void NameFollowsHeaderWhenExpanderIsReused()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var expanderXaml in new[] { ExpanderWithHeader, ExpanderWithTextBlockInHeader })
                {
                    var repeater = new ItemsRepeater()
                    {
                        ItemTemplate = LoadItemTemplate(expanderXaml),
                        ItemsSource = new List<string>() { "Printers", "Scanners" },
                    };
                    Content = repeater;
                    Content.UpdateLayout();

                    var expanders = new[] { repeater.TryGetElement(0), repeater.TryGetElement(1) };
                    Verify.AreEqual("Printers, Scanners", string.Join(", ", expanders.Select(GetName)), "The names of the first items.");

                    repeater.ItemsSource = new List<string>() { "Keyboards", "Mice" };
                    Content.UpdateLayout();

                    var expandersOfNewItems = new[] { repeater.TryGetElement(0), repeater.TryGetElement(1) };
                    Verify.IsTrue(expandersOfNewItems.Intersect(expanders).Any(element => element != null), "The repeater reuses its Expanders.");
                    Verify.AreEqual("Keyboards, Mice", string.Join(", ", expandersOfNewItems.Select(GetName)), "The names of the new items.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "An item of a ListView whose template is an Expander is named after the header that the Expander has now.")]
        public void ListViewItemNameFollowsHeader()
        {
            VerifyListViewItemNameFollowsHeader(ExpanderWithHeader, (expander, text) => expander.Header = text);
        }

        [TestMethod]
        [TestProperty("Description", "An item of a ListView whose template is an Expander is named after the text that the TextBlock in the header has now.")]
        public void ListViewItemNameFollowsTextBlockInHeader()
        {
            VerifyListViewItemNameFollowsHeader(ExpanderWithTextBlockInHeader, (expander, text) => ((TextBlock)expander.Header).Text = text ?? "");
        }

        private void VerifyListViewItemNameFollowsHeader(string expanderXaml, Action<Expander, string> changeHeader)
        {
            ListView listView = null;
            RunOnUIThread.Execute(() =>
            {
                listView = new ListView()
                {
                    ItemTemplate = LoadItemTemplate(expanderXaml),
                    ItemsSource = new List<string>() { "Printers" },
                };
                Content = listView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var item = listView.ContainerFromIndex(0) as ListViewItem;
                var expander = item?.ContentTemplateRoot as Expander;
                Verify.IsNotNull(expander, "The item shows an Expander.");
                if (expander == null)
                {
                    return;
                }

                Verify.AreEqual("Printers", GetName(item), "The header of its Expander is the name of the item.");
                changeHeader(expander, "Scanners");
                Verify.AreEqual("Scanners", GetName(item), "The name of the item follows the header of its Expander.");
                changeHeader(expander, null);
                Verify.AreEqual("Content", GetName(item), "The item is not named after a header that is gone.");
            });
        }

        private const string ExpanderWithHeader =
            @"<controls:Expander Header='{Binding}'>
                <TextBlock Text='Content'/>
              </controls:Expander>";

        private const string ExpanderWithTextBlockInHeader =
            @"<controls:Expander>
                <controls:Expander.Header>
                  <TextBlock Text='{Binding}'/>
                </controls:Expander.Header>
                <TextBlock Text='Content'/>
              </controls:Expander>";

        private static Expander CreateExpander(object header)
        {
            return new Expander() { Header = header, Content = new TextBlock() { Text = "Content" } };
        }

        private static DataTemplate LoadItemTemplate(string xaml)
        {
            return (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                xmlns:controls='using:Microsoft.UI.Xaml.Controls'>" + xaml + "</DataTemplate>");
        }

        private static string GetName(UIElement element)
        {
            return element == null ? "<no element>" : FrameworkElementAutomationPeer.CreatePeerForElement(element)?.GetName();
        }
    }
}