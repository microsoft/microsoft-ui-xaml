// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using System;
using System.Linq;
using System.Collections.Generic;
using MUXControlsTestApp;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using MUXControls.TestAppUtils;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class NumberBoxTests : ApiTestBase
    {
        [TestMethod]
        public void VerifyExpressionWithManyOperandsAndNegativeNumbers()
        {
            var numberBox = SetupNumberBox();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                numberBox.AcceptsExpression = true;
                numberBox.NumberFormatter = new global::Windows.Globalization.NumberFormatting.DecimalFormatter(
                    new[] { "en-US" }, "US");

                var operands = Enumerable.Range(1, 256).Select(value =>
                    (value % 2 == 0 ? "-" : "") + value.ToString(global::System.Globalization.CultureInfo.InvariantCulture));
                numberBox.Text = "(" + string.Join(" + ", operands) + ") * 2";

                Verify.AreEqual(-256.0, numberBox.Value,
                    "A long expression must preserve token boundaries, unary negative numbers and parentheses.");
            });
        }

        [TestMethod]
        public void VerifyExpressionTokenizationWithDecimalCommaAndInvalidSuffix()
        {
            var numberBox = SetupNumberBox();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                numberBox.AcceptsExpression = true;
                numberBox.NumberFormatter = new global::Windows.Globalization.NumberFormatting.DecimalFormatter(
                    new[] { "fr-FR" }, "FR");
                numberBox.Text = "1,5 + -2,5 * (3 + 1)";
                Verify.AreEqual(-8.5, numberBox.Value, "Numeric prefixes must be parsed by the configured locale.");

                numberBox.Text = "1,5 + --2,5";
                Verify.AreEqual(-8.5, numberBox.Value, "An invalid negative-number suffix must not commit a partial expression.");

                numberBox.Text = "1,5 + (2,5 * 3";
                Verify.AreEqual(-8.5, numberBox.Value, "Unmatched parentheses must not commit a partial expression.");
            });
        }

        [TestMethod]
        public void VerifyTextAlignmentPropogates()
        {
            var numberBox = SetupNumberBox();
            TextBox textBox = null;

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();

                textBox = TestUtilities.FindDescendents<TextBox>(numberBox).Where(e => e.Name == "InputBox").Single();
                Verify.AreEqual(TextAlignment.Left, textBox.TextAlignment, "The default TextAlignment should be left.");

                numberBox.TextAlignment = TextAlignment.Right;
                Content.UpdateLayout();

                Verify.AreEqual(TextAlignment.Right, textBox.TextAlignment, "The TextAlignment should have been updated to Right.");
            });
        }

        [TestMethod]
        [Description("Verifies that a new template shows the header, and also a header that is set later.")]
        public void VerifyNewTemplateShowsHeader()
        {
            var numberBox = SetupNumberBox();

            Verify.AreEqual("Amount", GetHeaderAfter(numberBox, n => n.Header = "Amount"), "The default template should show the header.");
            Verify.AreEqual("Amount", GetHeaderAfter(numberBox, n => n.Template = LoadTemplate(hasHeaderPresenter: true)), "The new template should show the header.");
            Verify.AreEqual("Price", GetHeaderAfter(numberBox, n => n.Header = "Price"), "The new template should show a header that is set later.");
            Verify.AreEqual("", GetHeaderAfter(numberBox, n => n.Header = null), "The new template should hide the header when it's taken away.");
        }

        [TestMethod]
        [Description("Verifies that a header that is an element moves to the new template, also after a template that has no place for it.")]
        public void VerifyNewTemplateShowsHeaderElement()
        {
            var numberBox = SetupNumberBox();

            Verify.AreEqual("Amount", GetHeaderAfter(numberBox, n => n.Header = new TextBlock { Text = "Amount" }), "The default template should show the header.");
            Verify.AreEqual("Amount", GetHeaderAfter(numberBox, n => n.Template = LoadTemplate(hasHeaderPresenter: true)), "The new template should show the header.");
            Verify.AreEqual("", GetHeaderAfter(numberBox, n => n.Template = LoadTemplate(hasHeaderPresenter: false)), "This template has no place for the header.");
            Verify.AreEqual("Amount", GetHeaderAfter(numberBox, n => n.Template = LoadTemplate(hasHeaderPresenter: true)), "The header should be back with the next template.");
        }

        [TestMethod]
        public void VerifyInputScopePropogates()
        {
            var numberBox = SetupNumberBox();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var inputTextBox = TestUtilities.FindDescendents<TextBox>(numberBox).Where(e => e.Name == "InputBox").Single();

                Verify.AreEqual(1, inputTextBox.InputScope.Names.Count);
                Verify.AreEqual(InputScopeNameValue.Number, inputTextBox.InputScope.Names[0].NameValue, "The default InputScope should be 'Number'.");

                var scopeName = new InputScopeName();
                scopeName.NameValue = InputScopeNameValue.CurrencyAmountAndSymbol;
                var scope = new InputScope();
                scope.Names.Add(scopeName);

                numberBox.InputScope = scope;
                Content.UpdateLayout();

                Verify.AreEqual(1, inputTextBox.InputScope.Names.Count);
                Verify.AreEqual(InputScopeNameValue.CurrencyAmountAndSymbol, inputTextBox.InputScope.Names[0].NameValue, "The InputScope should be 'CurrencyAmountAndSymbol'.");
            });

            return;
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // Task 31597497: DCPP Bug: Unreliable test, UAP.Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NumberBoxTests.VerifyIsEnabledChangeUpdatesVisualState
        public void VerifyIsEnabledChangeUpdatesVisualState()
        {
            var numberBox = SetupNumberBox();

            VisualStateGroup commonStatesGroup = null;
            RunOnUIThread.Execute(() =>
            {
                // Check 1: Set IsEnabled to true.
                numberBox.IsEnabled = true;
                Content.UpdateLayout();

                var numberBoxLayoutRoot = (FrameworkElement)VisualTreeHelper.GetChild(numberBox, 0);
                commonStatesGroup = VisualStateManager.GetVisualStateGroups(numberBoxLayoutRoot).First(vsg => vsg.Name.Equals("CommonStates"));

                Verify.AreEqual("Normal", commonStatesGroup.CurrentState.Name);

                // Check 2: Set IsEnabled to false.
                numberBox.IsEnabled = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Disabled", commonStatesGroup.CurrentState.Name);

                // Check 3: Set IsEnabled back to true.
                numberBox.IsEnabled = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Normal", commonStatesGroup.CurrentState.Name);
            });
        }

        [TestMethod]
        public void VerifyUIANameWithElementHeader()
        {
            NumberBox numberBox = null;
            TextBlock header = null;
            TextBlock label = null;

            RunOnUIThread.Execute(() =>
            {
                header = new TextBlock { Text = "Weight" };
                label = new TextBlock { Text = "Size" };
                numberBox = new NumberBox { Header = header };

                var panel = new StackPanel();
                panel.Children.Add(label);
                panel.Children.Add(numberBox);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIANames(numberBox, "Weight", "A TextBlock header gives its text.");

                header.Text = "Height";
                VerifyUIANames(numberBox, "Height", "The name follows the text of the header.");

                var unit = new Run { Text = " (m)" };
                header.Inlines.Add(unit);
                unit.Text = " (cm)";
                VerifyUIANames(numberBox, "Height (cm)", "The name follows the Runs of the header.");

                AutomationProperties.SetName(header, "Height in centimeters");
                VerifyUIANames(numberBox, "Height in centimeters", "The header's own name comes before its text.");

                numberBox.Header = "Width";
                VerifyUIANames(numberBox, "Width", "A string header gives the string.");

                var panelHeader = new StackPanel();
                numberBox.Header = panelHeader;
                VerifyUIANames(numberBox, "", "A panel without a name gives none, and the string is gone.");

                AutomationProperties.SetName(panelHeader, "Depth");
                VerifyUIANames(numberBox, "Depth", "A panel that gets a name gives that name.");

                numberBox.Header = "Width";
                numberBox.Header = null;
                VerifyUIANames(numberBox, "", "Headers that were removed leave no name behind.");

                numberBox.Header = new TextBlock { Text = "Length" };
                VerifyUIANames(numberBox, "Length", "A TextBlock header set after loading gives its text.");

                AutomationProperties.SetLabeledBy(numberBox, label);
                VerifyUIANames(numberBox, "Size", "The label from the app comes before the header.");

                numberBox.ClearValue(AutomationProperties.LabeledByProperty);
                VerifyUIANames(numberBox, "Length", "Without the label from the app, the header gives the name again.");

                AutomationProperties.SetLabeledBy(numberBox, label);
                AutomationProperties.SetName(numberBox, "Cargo length");
                VerifyUIANames(numberBox, "Cargo length", "The name from the app comes before both.");

                AutomationProperties.SetName(numberBox, "");
                VerifyUIANames(numberBox, "Size", "Without the name from the app, its label gives the name again.");

                numberBox.ClearValue(AutomationProperties.LabeledByProperty);
                VerifyUIANames(numberBox, "Length", "Without both, the header gives the name again.");

                numberBox.Header = new HyperlinkButton { Content = "Weight" };
                VerifyUIANames(numberBox, "Weight", "A header gives what its automation peer says.");

                numberBox.Header = new TextBlock { Text = "Width", Visibility = Visibility.Collapsed };
                VerifyUIANames(numberBox, "", "A collapsed header gives no name.");

                numberBox.Header = new UserControl();
                VerifyUIANames(numberBox, "", "An unnamed UIElement header does not fall back to its CLR type name.");

                var selfLabeled = new TextBlock { Text = "Depth" };
                AutomationProperties.SetLabeledBy(selfLabeled, numberBox);
                numberBox.Header = selfLabeled;
                VerifyUIANames(numberBox, "Depth", "A header that has the NumberBox as its label still gives its text.");

                // The InputBox keeps what it has on its own, even when it has the same words as a previously forwarded name.
                var inputBox = GetInputBox(numberBox);
                numberBox.Header = "";
                Verify.AreEqual(DependencyProperty.UnsetValue, inputBox.ReadLocalValue(AutomationProperties.NameProperty),
                    "InputBox: An empty string header does not write a local empty Name.");
                numberBox.Header = "Load";
                AutomationProperties.SetName(inputBox, new string("Load".ToCharArray()));
                numberBox.Header = null;
                Verify.AreEqual("Load", GetPeerName(inputBox), "InputBox: A name set directly on InputBox stays even with the same words.");

                AutomationProperties.SetName(inputBox, "Load");
                inputBox.SetBinding(AutomationProperties.LabeledByProperty, new Binding());
                numberBox.Header = new TextBlock { Text = "Distance" };
                Verify.AreEqual("Load", GetPeerName(inputBox), "InputBox: A name of its own stays when the header changes.");

                inputBox.ClearValue(AutomationProperties.NameProperty);
                numberBox.DataContext = new TextBlock { Text = "Amount" };
                Verify.AreEqual("Amount", GetPeerName(inputBox), "InputBox: A label of its own stays too, also a binding that gets its value later.");

                var style = new Style(typeof(TextBox)) { BasedOn = inputBox.Style };
                style.Setters.Add(new Setter(AutomationProperties.LabeledByProperty, new TextBlock { Text = "Mass" }));
                inputBox.ClearValue(AutomationProperties.LabeledByProperty);
                inputBox.Style = style;
                numberBox.Header = new TextBlock { Text = "Volume" };
                Verify.AreEqual("Mass", GetPeerName(inputBox), "InputBox: A label from its style stays as well.");
            });
        }

        [TestMethod]
        public void VerifyUIALabelFromInputBoxStyle()
        {
            NumberBox numberBox = null;
            TextBlock label = null;
            TextBox inputBox = null;

            RunOnUIThread.Execute(() =>
            {
                label = new TextBlock { Text = "Size" };
                numberBox = new NumberBox { Header = new TextBlock { Text = "Weight" } };

                var panel = new StackPanel();
                panel.Children.Add(label);
                panel.Children.Add(numberBox);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                inputBox = GetInputBox(numberBox);
                var templateStyle = inputBox.Style;
                var labelStyle = new Style(typeof(TextBox)) { BasedOn = templateStyle };
                labelStyle.Setters.Add(new Setter(AutomationProperties.LabeledByProperty, new TextBlock { Text = "Mass" }));
                VerifyUIANames(numberBox, "Weight", "The header gives the name before the InputBox has a label of its own.");

                inputBox.Style = labelStyle;
                Verify.AreEqual("Mass", GetPeerName(inputBox), "InputBox: A label from a style that comes later replaces the header.");

                numberBox.Header = new TextBlock { Text = "Height" };
                Verify.AreEqual("Mass", GetPeerName(inputBox), "InputBox: The label from the style stays when the header changes.");

                AutomationProperties.SetLabeledBy(numberBox, label);
                VerifyUIANames(numberBox, "Size", "The label from the app comes before the style.");

                numberBox.ClearValue(AutomationProperties.LabeledByProperty);
                Verify.AreEqual("Mass", GetPeerName(inputBox), "InputBox: Without the label from the app, the style gives the label again.");

                inputBox.Style = templateStyle;
                VerifyUIANames(numberBox, "Height", "Without a label from the style, the header gives the name again.");

                var implicitStyle = new Style(typeof(TextBox));
                implicitStyle.Setters.Add(new Setter(AutomationProperties.LabeledByProperty, new TextBlock { Text = "Volume" }));
                inputBox.Resources.Add(typeof(TextBox), implicitStyle);
                inputBox.ClearValue(FrameworkElement.StyleProperty);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Volume", GetPeerName(inputBox), "InputBox: The label from an implicit style replaces the header too.");
            });
        }

        [TestMethod]
        public void VerifyUIANameAfterNestedApplyTemplate()
        {
            NumberBox numberBox = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox { Header = new TextBlock { Text = "Weight" } };
                AutomationProperties.SetName(numberBox, "Cargo");
                Content = numberBox;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                const string template =
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='InputBox'/>
                      </ControlTemplate>";

                // The first round applies it from the name callback, the second one from the label callback.
                foreach (var watchedProperty in new[] { AutomationProperties.NameProperty, AutomationProperties.LabeledByProperty })
                {
                    var oldInputBox = GetInputBox(numberBox);
                    if (watchedProperty == AutomationProperties.NameProperty)
                    {
                        // Makes the next forwarded name a change, which happens while the next template is being applied.
                        AutomationProperties.SetName(oldInputBox, "Load");
                    }

                    bool appliedAgain = false;
                    oldInputBox.RegisterPropertyChangedCallback(watchedProperty, (sender, property) =>
                    {
                        if (!appliedAgain)
                        {
                            appliedAgain = true;
                            numberBox.Template = (ControlTemplate)XamlReader.Load(template);
                            numberBox.ApplyTemplate();
                            oldInputBox.ClearValue(AutomationProperties.LabeledByProperty);
                        }
                    });
                    numberBox.Template = (ControlTemplate)XamlReader.Load(template);
                    numberBox.ApplyTemplate();
                    Verify.IsTrue(appliedAgain, "The template is applied again from inside OnApplyTemplate.");
                    Verify.AreEqual(DependencyProperty.UnsetValue, oldInputBox.ReadLocalValue(AutomationProperties.LabeledByProperty),
                        "A TextBox that was replaced is not written to again.");

                    AutomationProperties.SetName(numberBox, "");
                    numberBox.Header = new TextBlock { Text = "Height" };
                    VerifyUIANames(numberBox, "Height", "The name follows the header after the nested call.");
                    AutomationProperties.SetName(numberBox, "Cargo");
                }
            });
        }

        [TestMethod]
        public void VerifyUIANameWithBoundHeaderText()
        {
            NumberBox numberBox = null;

            RunOnUIThread.Execute(() =>
            {
                var header = new TextBlock();
                header.SetBinding(TextBlock.TextProperty, new Binding());
                numberBox = new NumberBox { Header = header, DataContext = "", Minimum = 0, Maximum = 100 };
                Content = numberBox;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIANames(numberBox, "", "The header has no text yet.");

                numberBox.DataContext = "Weight";
                VerifyUIANames(numberBox, "Weight", "The name follows text that arrives after the template was applied.");

                numberBox.DataContext = "Height";
                VerifyUIANames(numberBox, "Height", "The name follows the bound text.");
            });
        }

        [TestMethod]
        public void VerifyUIANameBehavior()
        {
            NumberBox numberBox = null;
            TextBox textBox = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox();
                Content = numberBox;
                Content.UpdateLayout();

                textBox = TestPage.FindVisualChildrenByType<TextBox>(numberBox)[0];
                Verify.IsNotNull(textBox);
                numberBox.Header = "Some header";
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIAName("Some header");
                numberBox.Header = new Button();
                AutomationProperties.SetName(numberBox, "Some UIA name");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIAName("Some UIA name");
                numberBox.Header = new Button();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIAName("Some UIA name");
                numberBox.Minimum = 0;
                numberBox.Maximum = 10;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIAName("Some UIA name Minimum0 Maximum10");
                numberBox.Minimum = 50;
                numberBox.Maximum = 100;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyUIAName("Some UIA name Minimum50 Maximum100");
            });

            void VerifyUIAName(string value)
            {
                Verify.AreEqual(value, FrameworkElementAutomationPeer.CreatePeerForElement(textBox).GetName());
            }
        }

        // Makes the change and returns the text of the header that the NumberBox shows after it, or "" if it shows none.
        private static string GetHeaderAfter(NumberBox numberBox, Action<NumberBox> change)
        {
            string header = "";

            RunOnUIThread.Execute(() => change(numberBox));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var presenter = TestUtilities.FindDescendents<ContentPresenter>(numberBox)
                    .FirstOrDefault(e => e.Name == "HeaderContentPresenter" && e.Visibility == Visibility.Visible);
                var textBlock = presenter == null ? null : TestUtilities.FindDescendents<TextBlock>(presenter).FirstOrDefault();
                if (textBlock != null && textBlock.ActualHeight > 0)
                {
                    header = textBlock.Text;
                }
            });

            return header;
        }

        // Its header presenter is hidden at first, like the one of the default template.
        private static ControlTemplate LoadTemplate(bool hasHeaderPresenter)
        {
            return (ControlTemplate)XamlReader.Load(
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                   xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                   TargetType='controls:NumberBox'>
                    <StackPanel>" +
                      (hasHeaderPresenter ? "<ContentPresenter x:Name='HeaderContentPresenter' Content='{TemplateBinding Header}' Visibility='Collapsed'/>" : "") +
                      @"<TextBox x:Name='InputBox'/>
                    </StackPanel>
                  </ControlTemplate>");
        }

        private NumberBox SetupNumberBox()
        {
            NumberBox numberBox = null;
            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox();
                Content = numberBox;
            });

            return numberBox;
        }

        private static TextBox GetInputBox(NumberBox numberBox)
        {
            return TestUtilities.FindDescendents<TextBox>(numberBox).Single(e => e.Name == "InputBox");
        }

        private static string GetPeerName(UIElement element)
        {
            return FrameworkElementAutomationPeer.CreatePeerForElement(element).GetName();
        }

        private static void VerifyUIANames(NumberBox numberBox, string name, string message)
        {
            Verify.AreEqual(name, GetPeerName(numberBox), "NumberBox: " + message);
            Verify.AreEqual(name, GetPeerName(GetInputBox(numberBox)), "InputBox: " + message);
        }
    }
}
