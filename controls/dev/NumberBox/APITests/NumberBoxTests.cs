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
using Microsoft.UI.Xaml.Input;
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
        public void LifecycleRegression_SpinPlacementAfterReentry()
        {
            NumberBox numberBox = null;
            Grid firstHost = null;
            Grid secondHost = null;
            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox { Value = 12, SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Inline };
                firstHost = new Grid();
                secondHost = new Grid();
                firstHost.Children.Add(numberBox);
                Content = new StackPanel { Children = { firstHost, secondHost } };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifySpinState("SpinButtonsVisible");
                firstHost.Children.Remove(numberBox);
                secondHost.Children.Add(numberBox);
                numberBox.SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Compact;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifySpinState("SpinButtonsPopup");
                secondHost.Children.Remove(numberBox);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                numberBox.SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Inline;
                firstHost.Children.Add(numberBox);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => VerifySpinState("SpinButtonsVisible"));

            void VerifySpinState(string expected)
            {
                var input = TestUtilities.FindDescendents<TextBox>(numberBox).Single(e => e.Name == "InputBox");
                var inputRoot = (FrameworkElement)VisualTreeHelper.GetChild(input, 0);
                var spinStates = VisualStateManager.GetVisualStateGroups(inputRoot).Single(group => group.Name == "SpinButtonStates");
                Verify.AreEqual(expected, spinStates.CurrentState.Name, "The input template must honor spin placement after re-entry.");
                Verify.AreEqual(12.0, numberBox.Value);
            }
        }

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
    }
}
