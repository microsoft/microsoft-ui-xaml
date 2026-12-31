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

        [TestMethod]
        public void VerifyValueIsRecoercedWhenRangeChangesAfterValue()
        {
            RunOnUIThread.Execute(() =>
            {
                // A recycled ListView container gets the new item's Value before its Minimum/Maximum (#10182).
                var numberBox = new NumberBox() { Minimum = 3, Value = 3 };
                numberBox.Value = 1;
                Verify.AreEqual(3.0, numberBox.Value, "Value below the current Minimum is coerced up to Minimum.");
                numberBox.Minimum = 1;
                Verify.AreEqual(1.0, numberBox.Value, "Lowering Minimum must restore the Value that was requested before it.");
            });
        }

        [TestMethod]
        public void VerifyValueIsRecoercedWhenMaximumRisesAfterValue()
        {
            RunOnUIThread.Execute(() =>
            {
                var numberBox = new NumberBox() { Maximum = 3, Value = 3 };
                numberBox.Value = 5;
                Verify.AreEqual(3.0, numberBox.Value, "Value above the current Maximum is coerced down to Maximum.");
                numberBox.Maximum = 10;
                Verify.AreEqual(5.0, numberBox.Value, "Raising Maximum must restore the Value that was requested before it.");
            });
        }

        [TestMethod]
        public void VerifyValueStaysCoercedWhenRangeStillExcludesIt()
        {
            RunOnUIThread.Execute(() =>
            {
                var numberBox = new NumberBox() { Minimum = 0, Maximum = 10, Value = 5 };
                numberBox.Value = 20;
                Verify.AreEqual(10.0, numberBox.Value, "Value above Maximum stays coerced while the range does not change.");
                numberBox.Minimum = 2;
                Verify.AreEqual(10.0, numberBox.Value, "The requested Value is still above the new range, so it is coerced to Maximum again.");
            });
        }

        [TestMethod]
        public void VerifyUserInputKeepsCoercedValueWhenRangeChanges()
        {
            var numberBox = SetupNumberBox();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                numberBox.Maximum = 10;
                numberBox.Text = "20";
                Verify.AreEqual(10.0, numberBox.Value, "Text above Maximum is coerced to Maximum.");

                numberBox.Maximum = 30;
                Verify.AreEqual(10.0, numberBox.Value, "Raising Maximum must not bring back out-of-range text input.");

                var rangeValueProvider = (Microsoft.UI.Xaml.Automation.Provider.IRangeValueProvider)
                    FrameworkElementAutomationPeer.CreatePeerForElement(numberBox).GetPattern(PatternInterface.RangeValue);
                rangeValueProvider.SetValue(40);
                Verify.AreEqual(30.0, numberBox.Value, "A UI Automation value above Maximum is coerced to Maximum.");

                numberBox.Maximum = 50;
                Verify.AreEqual(30.0, numberBox.Value, "Raising Maximum must not bring back an out-of-range UI Automation value.");
            });
        }

        [TestMethod]
        public void VerifyRepeatedValueReplacesRequestedValue()
        {
            RunOnUIThread.Execute(() =>
            {
                var numberBox = new NumberBox() { Maximum = 10 };
                numberBox.Value = 20;
                Verify.AreEqual(10.0, numberBox.Value);

                // Same as the current Value, so no property change is raised; it still replaces the requested 20.
                numberBox.Value = 10;
                numberBox.Maximum = 30;
                Verify.AreEqual(10.0, numberBox.Value, "Raising Maximum must not bring back a Value that was replaced since.");
            });
        }

        [TestMethod]
        public void VerifyAutomationValueClampIsFinalBeforeValueChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var numberBox = new NumberBox() { Maximum = 10 };
                Content = numberBox;
                Content.UpdateLayout();

                var reportedValues = new List<double>();
                numberBox.ValueChanged += (sender, args) =>
                {
                    reportedValues.Add(args.NewValue);
                    if (args.NewValue == 10)
                    {
                        // The app widens the range while handling the clamped value.
                        numberBox.Maximum = 30;
                    }
                };

                var rangeValueProvider = (Microsoft.UI.Xaml.Automation.Provider.IRangeValueProvider)
                    FrameworkElementAutomationPeer.CreatePeerForElement(numberBox).GetPattern(PatternInterface.RangeValue);
                rangeValueProvider.SetValue(20);

                Verify.AreEqual(1, reportedValues.Count, "ValueChanged is raised once, for the clamped value.");
                Verify.AreEqual(10.0, reportedValues[0]);
                Verify.AreEqual(10.0, numberBox.Value, "User input keeps the clamped value it reported, even if a ValueChanged handler widens the range.");
            });
        }

        [TestMethod]
        public void VerifyTypedValueEqualToClampedValueIsKeptWhenRangeWidens()
        {
            RunOnUIThread.Execute(() =>
            {
                var numberBox = new NumberBox() { Maximum = 10, AcceptsExpression = true };
                Content = numberBox;
                Content.UpdateLayout();

                numberBox.Value = 20;
                Verify.AreEqual(10.0, numberBox.Value, "Value above Maximum is coerced to Maximum.");

                // Text input that evaluates to the clamped Value, so Value itself doesn't change.
                numberBox.Text = "5+5";
                Verify.AreEqual("10", numberBox.Text, "The expression is evaluated and reformatted.");

                numberBox.Maximum = 30;
                Verify.AreEqual(10.0, numberBox.Value, "Text input equal to the clamped Value is the user's choice and must stay when the range widens.");
            });
        }

        [TestMethod]
        public void VerifyWhitespacePaddedTextCommitsClampedValue()
        {
            var numberBox = SetupNumberBox();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                numberBox.Maximum = 10;
                numberBox.Value = 20;
                Verify.AreEqual(10.0, numberBox.Value, "The requested Value is initially clamped to Maximum.");

                numberBox.Text = " 10 ";
                Verify.AreEqual("10", numberBox.Text, "Explicit whitespace-padded input is validated and reformatted.");

                numberBox.Maximum = 30;
                Verify.AreEqual(10.0, numberBox.Value,
                    "Explicit text input must commit the clamped value even when trimming produces the last formatted text.");
            });
        }

        [TestMethod]
        public void VerifyEqualValueWriteAfterClampIsNotReplayed()
        {
            NumberBox numberBox = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox() { Maximum = 10 };
                Content = numberBox;
                Content.UpdateLayout();

                numberBox.Value = 20;
                Verify.AreEqual(10.0, numberBox.Value);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // SetValue bypasses the Value setter, and an equal value raises no property change.
                numberBox.SetValue(NumberBox.ValueProperty, 10.0);
                numberBox.Maximum = 30;
                Verify.AreEqual(10.0, numberBox.Value, "A clamped Value from an earlier pass must not be replayed over a later write of the same value.");
            });
        }

        [TestMethod]
        public void VerifyClampedRequestIsNotReplayedInNextQueuedCallback()
        {
            NumberBox numberBox = null;
            double valueAfterWidening = double.NaN;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox() { Maximum = 10 };
                Content = numberBox;
                Content.UpdateLayout();

                // Two consecutive UI-thread callbacks with no idle time between them.
                numberBox.DispatcherQueue.TryEnqueue(() =>
                {
                    numberBox.Value = 20;
                });
                numberBox.DispatcherQueue.TryEnqueue(() =>
                {
                    numberBox.SetValue(NumberBox.ValueProperty, 10.0);
                    numberBox.Maximum = 30;
                    valueAfterWidening = numberBox.Value;
                });
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(10.0, valueAfterWidening, "A clamped Value from an earlier callback must not be replayed over a later write of the same value.");
            });
        }

        [TestMethod]
        public void VerifyRebindToValueEqualToStaleClampKeepsNewItemValue()
        {
            // A {Binding} container rebound to an item whose value equals the previous item's clamp: the equal Value write
            // raises no property change, so only the earlier request is known.
            NumberBox numberBox = null;
            var first = new NumberBoxRangeTestItem() { Min = 10, Current = 3 };
            var second = new NumberBoxRangeTestItem() { Min = 0, Current = 10 };

            RunOnUIThread.Execute(() =>
            {
                numberBox = (NumberBox)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                    @"<NumberBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        Value='{Binding Current, Mode=TwoWay}'
                        Minimum='{Binding Min}' />");
                numberBox.DataContext = first;
                Content = numberBox;
                Content.UpdateLayout();
                Verify.AreEqual(10.0, numberBox.Value, "The first item's out-of-range Current is coerced to its Minimum.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                numberBox.DataContext = second;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, numberBox.Minimum);
                Verify.AreEqual(10.0, second.Current, "Rebinding must not write the previous item's clamped request into the new item.");
                Verify.AreEqual(10.0, numberBox.Value);
            });
        }

        [TestMethod]
        public void VerifyRebindingDoesNotCorruptTwoWayBoundValue()
        {
            NumberBox numberBox = null;
            var first = new NumberBoxRangeTestItem() { Min = 3, Current = 3 };
            var second = new NumberBoxRangeTestItem() { Min = 1, Current = 1 };

            RunOnUIThread.Execute(() =>
            {
                numberBox = (NumberBox)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                    @"<NumberBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        Value='{Binding Current, Mode=TwoWay}'
                        Minimum='{Binding Min}' />");
                numberBox.DataContext = first;
                Content = numberBox;
                Content.UpdateLayout();
                Verify.AreEqual(3.0, numberBox.Value);

                numberBox.DataContext = second;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1.0, numberBox.Minimum);
                Verify.AreEqual(1.0, second.Current, "Rebinding must not write the previous item's Minimum into the new item's Value.");
                Verify.AreEqual(3.0, first.Current, "The previous item must keep its Value.");
                Verify.AreEqual(1.0, numberBox.Value, "After rebinding, NumberBox must show the new item's Value, not one clamped to the previous item's Minimum.");
            });
        }

        [TestMethod]
        public void VerifyListViewReorderDoesNotCorruptXBindTwoWayValue()
        {
            NumberBoxRangeBindingControl control = null;
            global::System.Collections.ObjectModel.ObservableCollection<NumberBoxRangeTestItem> items = null;

            RunOnUIThread.Execute(() =>
            {
                // Same template and data as the issue (#10182): Value="{x:Bind Current, Mode=TwoWay}" Minimum="{x:Bind Min}".
                control = new NumberBoxRangeBindingControl();
                items = control.Items;
                items.Add(new NumberBoxRangeTestItem() { Min = 3, Current = 3 });
                items.Add(new NumberBoxRangeTestItem() { Min = 1, Current = 1 });
                items.Add(new NumberBoxRangeTestItem() { Min = 4, Current = 4 });
                items.Add(new NumberBoxRangeTestItem() { Min = 2, Current = 2 });
                Content = control;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Same bubble sort as the issue, ordering by Min.
                for (int i = items.Count - 1; i >= 0; i--)
                {
                    for (int j = 1; j <= i; j++)
                    {
                        if (items[j - 1].Min > items[j].Min)
                        {
                            items.Move(j - 1, j);
                        }
                    }
                }
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var numberBoxes = new List<NumberBox>();
                foreach (var item in items)
                {
                    var container = (ListViewItem)control.ListView.ContainerFromItem(item);
                    Verify.IsNotNull(container);
                    var numberBox = TestUtilities.FindDescendents<NumberBox>(container).Single();
                    numberBoxes.Add(numberBox);
                    Log.Comment($"Item Min={item.Min} Current={item.Current}; NumberBox Minimum={numberBox.Minimum} Value={numberBox.Value}");
                }

                for (int i = 0; i < items.Count; i++)
                {
                    Verify.AreEqual(items[i].Min, items[i].Current, "Reordering the ListView must not change any item's two-way bound Value.");
                    Verify.AreEqual(items[i].Current, numberBoxes[i].Value, "Each NumberBox must show its own item's Value after reordering.");
                }
            });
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
