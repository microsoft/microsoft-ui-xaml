// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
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

        [TestMethod]
        [TestProperty("Description", "A TwoWay {Binding} of NumberBox.Value to a float? property of a C# view model (no [Bindable], no XAML entry for float?) writes the new value back, so a second NumberBox bound to it follows. Clearing a NumberBox bound to an int? property (Value NaN) leaves the property unchanged.")]
        public void VerifyTwoWayBindingWritesValueToNullableProperties()
        {
            var viewModel = new NullableNumbersViewModel { Rate = 3f, Count = 4 };
            NumberBox rateBox1 = null;
            NumberBox rateBox2 = null;
            NumberBox countBox = null;

            RunOnUIThread.Execute(() =>
            {
                NumberBox MakeBox(string path)
                {
                    var box = new NumberBox();
                    box.SetBinding(NumberBox.ValueProperty, new Data.Binding
                    {
                        Path = new PropertyPath(path),
                        Mode = Data.BindingMode.TwoWay,
                        UpdateSourceTrigger = Data.UpdateSourceTrigger.PropertyChanged,
                    });
                    return box;
                }

                rateBox1 = MakeBox(nameof(NullableNumbersViewModel.Rate));
                rateBox2 = MakeBox(nameof(NullableNumbersViewModel.Rate));
                countBox = MakeBox(nameof(NullableNumbersViewModel.Count));
                var panel = new StackPanel { DataContext = viewModel };
                panel.Children.Add(rateBox1);
                panel.Children.Add(rateBox2);
                panel.Children.Add(countBox);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3.0, rateBox1.Value, "The float? value reaches NumberBox.Value.");

                rateBox1.Value = 5;
                Verify.IsTrue(viewModel.Rate == 5f, $"NumberBox.Value 5 is written back to the float? property (actual {viewModel.Rate}).");
                Verify.AreEqual(5.0, rateBox2.Value, "The second NumberBox bound to the float? property follows it.");

                countBox.Value = double.NaN;
                Verify.IsTrue(viewModel.Count == 4, $"A cleared NumberBox (NaN) leaves the int? property unchanged (actual {viewModel.Count}).");

                countBox.Value = 9;
                Verify.IsTrue(viewModel.Count == 9, $"NumberBox.Value 9 is written back to the int? property (actual {viewModel.Count}).");
            });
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

    // A plain C# view model, as in the report: no [Bindable], so {Binding} reaches it through ICustomPropertyProvider.
    public sealed class NullableNumbersViewModel : global::System.ComponentModel.INotifyPropertyChanged
    {
        private float? _rate;
        private int? _count;

        public event global::System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        public float? Rate { get => _rate; set { _rate = value; Raise(nameof(Rate)); } }
        public int? Count { get => _count; set { _count = value; Raise(nameof(Count)); } }

        private void Raise(string name) => PropertyChanged?.Invoke(this, new global::System.ComponentModel.PropertyChangedEventArgs(name));
    }
}
