// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using System.Linq;
using System.Threading;
using Windows.Globalization.NumberFormatting;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Additional NumberBox coverage: the typed accessors of the TextBox-forwarded properties, the NumberFormatter
    // validation, incomplete expressions, LabeledBy forwarding, the range in the forwarded name and the Compact spin-button
    // popup.
    [TestClass]
    public partial class NumberBoxCoverageTests : ApiTestBase
    {
        // Scenario: read the defaults of, then set and read back, every TextBox-forwarded NumberBox property
        //     (Description, InputScope, PlaceholderText, PreventKeyboardDisplayOnProgrammaticFocus, SelectionFlyout,
        //     SelectionHighlightColor, TextAlignment, TextReadingOrder) and Value, through the typed CLR properties and
        //     through the DependencyProperty identifiers; then load the control.
        // Expected: documented defaults; each typed setter/getter agrees with GetValue/SetValue of its identifier and
        //     with the value stored; the inner InputBox/description presenter show the values once loaded.
        // Failure means: a generated NumberBox typed accessor reads or writes the wrong dependency property, or a
        //     property is no longer forwarded to the template's TextBox.
        [TestMethod]
        public void VerifyTypedPropertiesRoundTripThroughDependencyProperties()
        {
            NumberBox numberBox = null;
            MenuFlyout selectionFlyout = null;
            SolidColorBrush highlightBrush = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox();

                Verify.IsNull(numberBox.Description);
                Verify.AreEqual("", numberBox.PlaceholderText);
                Verify.IsFalse(numberBox.PreventKeyboardDisplayOnProgrammaticFocus);
                Verify.IsNull(numberBox.SelectionFlyout);
                Verify.IsNull(numberBox.SelectionHighlightColor);
                Verify.AreEqual(TextAlignment.Left, numberBox.TextAlignment);
                Verify.AreEqual(TextReadingOrder.Default, numberBox.TextReadingOrder);
                Verify.IsTrue(double.IsNaN(numberBox.Value), "The default Value is NaN (no value).");
                Verify.IsNotNull(numberBox.InputScope);
                if (numberBox.InputScope != null)
                {
                    Verify.AreEqual(1, numberBox.InputScope.Names.Count);
                    if (numberBox.InputScope.Names.Count > 0)
                    {
                        Verify.AreEqual(InputScopeNameValue.Number, numberBox.InputScope.Names[0].NameValue, "The default InputScope is Number.");
                    }
                }

                selectionFlyout = new MenuFlyout();
                highlightBrush = new SolidColorBrush(Microsoft.UI.Colors.Orange);
                var inputScope = new InputScope();
                inputScope.Names.Add(new InputScopeName { NameValue = InputScopeNameValue.CurrencyAmountAndSymbol });

                numberBox.Description = "A description";
                numberBox.InputScope = inputScope;
                numberBox.PlaceholderText = "Enter a number";
                numberBox.PreventKeyboardDisplayOnProgrammaticFocus = true;
                numberBox.SelectionFlyout = selectionFlyout;
                numberBox.SelectionHighlightColor = highlightBrush;
                numberBox.TextAlignment = TextAlignment.Right;
                numberBox.TextReadingOrder = TextReadingOrder.DetectFromContent;
                numberBox.Value = 12.5;

                Verify.AreEqual("A description", numberBox.Description);
                Verify.AreEqual("A description", numberBox.GetValue(NumberBox.DescriptionProperty));
                if (numberBox.InputScope != null && numberBox.InputScope.Names.Count > 0)
                {
                    Verify.AreEqual(InputScopeNameValue.CurrencyAmountAndSymbol, numberBox.InputScope.Names[0].NameValue);
                }
                Verify.IsTrue(ReferenceEquals(numberBox.InputScope, numberBox.GetValue(NumberBox.InputScopeProperty)));
                Verify.AreEqual("Enter a number", numberBox.PlaceholderText);
                Verify.AreEqual("Enter a number", numberBox.GetValue(NumberBox.PlaceholderTextProperty));
                Verify.IsTrue(numberBox.PreventKeyboardDisplayOnProgrammaticFocus);
                Verify.AreEqual(true, numberBox.GetValue(NumberBox.PreventKeyboardDisplayOnProgrammaticFocusProperty));
                Verify.IsTrue(ReferenceEquals(selectionFlyout, numberBox.SelectionFlyout));
                Verify.IsTrue(ReferenceEquals(selectionFlyout, numberBox.GetValue(NumberBox.SelectionFlyoutProperty)));
                Verify.IsTrue(ReferenceEquals(highlightBrush, numberBox.SelectionHighlightColor));
                Verify.IsTrue(ReferenceEquals(highlightBrush, numberBox.GetValue(NumberBox.SelectionHighlightColorProperty)));
                Verify.AreEqual(TextAlignment.Right, numberBox.TextAlignment);
                Verify.AreEqual(TextAlignment.Right, (TextAlignment)numberBox.GetValue(NumberBox.TextAlignmentProperty));
                Verify.AreEqual(TextReadingOrder.DetectFromContent, numberBox.TextReadingOrder);
                Verify.AreEqual(TextReadingOrder.DetectFromContent, (TextReadingOrder)numberBox.GetValue(NumberBox.TextReadingOrderProperty));
                Verify.AreEqual(12.5, numberBox.Value);
                Verify.AreEqual(12.5, (double)numberBox.GetValue(NumberBox.ValueProperty));

                // The dependency-property route and the typed route are the same storage.
                numberBox.SetValue(NumberBox.PlaceholderTextProperty, "Changed via DP");
                Verify.AreEqual("Changed via DP", numberBox.PlaceholderText);
                numberBox.SetValue(NumberBox.ValueProperty, 3.0);
                Verify.AreEqual(3.0, numberBox.Value);
                numberBox.Value = double.NaN;
                Verify.IsTrue(double.IsNaN(numberBox.Value), "NaN clears the value.");
                numberBox.PlaceholderText = "Enter a number";

                Content = numberBox;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var inputBox = TestUtilities.FindDescendents<TextBox>(numberBox).FirstOrDefault(e => e.Name == "InputBox");
                // The InputBox's own TextBox template also contains a "DescriptionPresenter" (its own, unset Description), so
                // select the NumberBox's presenter: the one that is not inside the InputBox.
                var descriptionPresenter = inputBox == null ? null : TestUtilities.FindDescendents<ContentPresenter>(numberBox)
                    .FirstOrDefault(e => e.Name == "DescriptionPresenter" && !IsDescendantOf(e, inputBox));
                Verify.IsNotNull(inputBox, "The template should contain the InputBox.");
                Verify.IsNotNull(descriptionPresenter, "The template should contain the DescriptionPresenter.");
                if (inputBox == null || descriptionPresenter == null)
                {
                    return;
                }

                Verify.AreEqual("Enter a number", inputBox.PlaceholderText);
                Verify.IsTrue(inputBox.PreventKeyboardDisplayOnProgrammaticFocus);
                Verify.IsTrue(ReferenceEquals(selectionFlyout, inputBox.SelectionFlyout));
                Verify.IsTrue(ReferenceEquals(highlightBrush, inputBox.SelectionHighlightColor));
                Verify.AreEqual(TextAlignment.Right, inputBox.TextAlignment);
                Verify.AreEqual(TextReadingOrder.DetectFromContent, inputBox.TextReadingOrder);
                Verify.IsTrue(inputBox.InputScope != null && inputBox.InputScope.Names.Count == 1, "The input box gets the NumberBox's InputScope.");
                if (inputBox.InputScope != null && inputBox.InputScope.Names.Count > 0)
                {
                    Verify.AreEqual(InputScopeNameValue.CurrencyAmountAndSymbol, inputBox.InputScope.Names[0].NameValue);
                }
                Verify.AreEqual("A description", descriptionPresenter.Content);
            });
        }

        // Scenario: assign a NumberFormatter that implements INumberFormatter2 but not INumberParser, and (on another
        //     NumberBox) one that implements both and then drive the box through it.
        // Expected: the first assignment throws ArgumentException; the second is accepted, is used to format Value
        //     and to parse typed text.
        // Failure means: NumberBox::ValidateNumberFormatter stops rejecting formatters that cannot parse (the box would
        //     later fail while validating input) or stops accepting valid custom formatters.
        [TestMethod]
        public void VerifyNumberFormatterMustAlsoParse()
        {
            RunOnUIThread.Execute(() =>
            {
                var rejecting = new NumberBox();
                // Due to a bug in C#/WinRT (https://github.com/microsoft/CsWinRT/issues/430) the message isn't checked.
                Verify.Throws<ArgumentException>(() => rejecting.NumberFormatter = new FormatterWithoutParser(),
                    "A NumberFormatter that is not an INumberParser must be rejected.");

                var accepting = new NumberBox();
                var formatter = new FormatterWithParser();
                accepting.NumberFormatter = formatter;
                Content = accepting;
                Content.UpdateLayout();

                accepting.Value = 3.5;
                Verify.AreEqual("<3.5>", accepting.Text, "Value is displayed through the custom formatter.");

                accepting.Text = "<8.25>";
                Verify.AreEqual(8.25, accepting.Value, "Typed text is parsed through the custom formatter.");
                Verify.AreEqual("<8.25>", accepting.Text);
            });
        }

        // Scenario: with expression evaluation on, commit "3 + 4" and then expressions that end in an operator without a
        //     right operand ("5 *", "2 ^", "8 /", "1 -"); repeat the incomplete ones with validation disabled.
        // Expected: the complete expression commits (7); an incomplete expression changes nothing: the value stays 7
        //     and, with the default validation, the text reverts to "7"; with validation disabled the text is kept.
        // Failure means: NumberBoxParser::ComputePostfixExpression evaluates an operator with fewer than two operands
        //     (reading an empty stack), committing a garbage value or crashing.
        [TestMethod]
        public void VerifyIncompleteExpressionsAreRejected()
        {
            var numberBox = SetupNumberBox();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                numberBox.AcceptsExpression = true;
                numberBox.NumberFormatter = new DecimalFormatter(new[] { "en-US" }, "US") { IntegerDigits = 1, FractionDigits = 0 };

                numberBox.Text = "3 + 4";
                Verify.AreEqual(7.0, numberBox.Value, "A complete expression commits its result.");

                foreach (string incomplete in new[] { "5 *", "2 ^", "8 /", "1 -", "1 +" })
                {
                    numberBox.Text = incomplete;
                    Verify.AreEqual(7.0, numberBox.Value, "'" + incomplete + "' must not change the value.");
                    Verify.AreEqual("7", numberBox.Text, "'" + incomplete + "' is reverted to the current value.");
                }

                numberBox.ValidationMode = NumberBoxValidationMode.Disabled;
                numberBox.Text = "5 *";
                Verify.AreEqual(7.0, numberBox.Value, "An incomplete expression does not change the value even without validation.");
                Verify.AreEqual("5 *", numberBox.Text, "With validation disabled the invalid text is kept.");
            });
        }

        // Scenario: set AutomationProperties.LabeledBy on a loaded NumberBox (twice), and on a NumberBox before its
        //     template exists.
        // Expected: the label is forwarded to the template's input TextBox immediately, and also when the template is
        //     applied later.
        // Failure means: NumberBox no longer re-evaluates the forwarded UIA properties when LabeledBy changes (or on
        //     template application), so screen readers would not associate the label with the inner text box.
        [TestMethod]
        public void VerifyLabeledByIsForwardedToInputBox()
        {
            NumberBox loaded = null;
            NumberBox late = null;
            TextBlock firstLabel = null;
            TextBlock secondLabel = null;
            TextBlock lateLabel = null;

            RunOnUIThread.Execute(() =>
            {
                firstLabel = new TextBlock { Text = "Quantity" };
                secondLabel = new TextBlock { Text = "Amount" };
                lateLabel = new TextBlock { Text = "Count" };

                loaded = new NumberBox();
                late = new NumberBox();
                AutomationProperties.SetLabeledBy(late, lateLabel);

                var panel = new StackPanel();
                panel.Children.Add(firstLabel);
                panel.Children.Add(secondLabel);
                panel.Children.Add(lateLabel);
                panel.Children.Add(loaded);
                panel.Children.Add(late);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var loadedInput = TestUtilities.FindDescendents<TextBox>(loaded).FirstOrDefault(e => e.Name == "InputBox");
                var lateInput = TestUtilities.FindDescendents<TextBox>(late).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(loadedInput, "The template should contain the InputBox.");
                Verify.IsNotNull(lateInput, "The template should contain the InputBox.");
                if (loadedInput == null || lateInput == null)
                {
                    return;
                }

                Verify.IsNull(AutomationProperties.GetLabeledBy(loadedInput), "No label is forwarded before one is set.");
                Verify.IsTrue(ReferenceEquals(lateLabel, AutomationProperties.GetLabeledBy(lateInput)), "A label set before the template existed is forwarded on template application.");

                AutomationProperties.SetLabeledBy(loaded, firstLabel);
                Verify.IsTrue(ReferenceEquals(firstLabel, AutomationProperties.GetLabeledBy(loadedInput)), "A label set on a loaded NumberBox is forwarded to the InputBox.");

                AutomationProperties.SetLabeledBy(loaded, secondLabel);
                Verify.IsTrue(ReferenceEquals(secondLabel, AutomationProperties.GetLabeledBy(loadedInput)), "A changed label is forwarded again.");
                Verify.IsTrue(ReferenceEquals(secondLabel, AutomationProperties.GetLabeledBy(loaded)));
            });
        }

        // Scenario: load a NumberBox with a header, Minimum 0.5, Maximum 9.5 and a German formatter; then change Maximum,
        //     replace the formatter, and set Maximum to infinity.
        // Expected: the name of the input TextBox gives Minimum and Maximum the way the box shows them as Value: "0,5" and
        //     "9,5" with the German formatter. An infinite Maximum reads as the infinity sign.
        // Failure means: NumberBox writes the range without its NumberFormatter, or keeps the old text when the formatter is
        //     replaced, so a screen reader says other numbers than the box shows.
        [TestMethod]
        public void VerifyRangeInInputBoxNameReadsLikeValue()
        {
            NumberBox numberBox = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox
                {
                    Header = "Weight",
                    Minimum = 0.5,
                    Maximum = 9.5,
                    NumberFormatter = new DecimalFormatter(new[] { "de-DE" }, "DE") { IntegerDigits = 1, FractionDigits = 0 }
                };
                Content = numberBox;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var inputBox = TestUtilities.FindDescendents<TextBox>(numberBox).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(inputBox, "The template should contain the InputBox.");
                if (inputBox == null)
                {
                    return;
                }

                Verify.AreEqual("Weight Minimum0,5 Maximum9,5", GetPeerName(inputBox), "A German range has decimal commas.");

                numberBox.Maximum = 3 * 1.1; // 3.3000000000000003
                Verify.AreEqual("Weight Minimum0,5 Maximum3,3", GetPeerName(inputBox), "The range is rounded like the value in the box.");

                numberBox.NumberFormatter = new PercentFormatter(new[] { "en-US" }, "US") { FractionDigits = 0 };
                Verify.AreEqual("Weight Minimum50% Maximum330%", GetPeerName(inputBox), "The range follows a new formatter.");

                numberBox.Maximum = double.PositiveInfinity;
                string name = GetPeerName(inputBox);
                Verify.IsTrue(name.Contains(" Maximum\u221E"), "An infinite Maximum reads as the infinity sign. Name: " + name);
            });
        }

        // Scenario: load a NumberBox that keeps its default formatter, then give it a header and Maximum 1000000.
        // Expected: the name of the input TextBox gives Maximum as 1000000, the way the box shows that number.
        // Failure means: NumberBox writes the range without its formatter, so numbers from one million up read like 1e+06.
        [TestMethod]
        public void VerifyRangeInInputBoxNameWithDefaultFormatter()
        {
            var numberBox = SetupNumberBox();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                numberBox.Header = "Weight";
                numberBox.Maximum = 1000000;

                var inputBox = TestUtilities.FindDescendents<TextBox>(numberBox).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(inputBox, "The template should contain the InputBox.");
                if (inputBox == null)
                {
                    return;
                }

                string peerName = GetPeerName(inputBox);
                Verify.IsTrue(peerName.StartsWith("Weight Maximum", StringComparison.Ordinal),
                    "The input box name keeps the Header and Maximum prefix: " + peerName);
                string formattedMaximum = peerName.Substring("Weight Maximum".Length);
                Verify.IsFalse(formattedMaximum.Contains("e+") || formattedMaximum.Contains("E+"),
                    "The default formatter writes one million without scientific notation: " + formattedMaximum);
                string digitsOnly = new string(formattedMaximum.Where(char.IsDigit).ToArray());
                Verify.AreEqual("1000000", digitsOnly,
                    "The default formatter writes one million with all its digits: " + formattedMaximum);
            });
        }

        // Scenario: an app's formatter writes nothing for 0 and throws for numbers that decimal can't hold. Load a NumberBox
        //     with it, Minimum 0 and Maximum 1e29; then set limits that it can write.
        // Expected: the control loads, and the name of the input TextBox gives the plain number for a limit that the formatter
        //     can't write. A text that starts with letters ("kr 5") is kept apart from the word before it.
        // Failure means: a limit that an app's formatter can't write breaks the control or is left out of the name.
        [TestMethod]
        public void VerifyRangeInInputBoxNameWhenFormatterCannotWriteIt()
        {
            NumberBox numberBox = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox
                {
                    Header = "Price",
                    Minimum = 0,
                    Maximum = 1e29,
                    NumberFormatter = new KronerFormatter()
                };
                Content = numberBox;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var inputBox = TestUtilities.FindDescendents<TextBox>(numberBox).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(inputBox, "The template should contain the InputBox.");
                if (inputBox == null)
                {
                    return;
                }

                Verify.AreEqual("Price Minimum0 Maximum1e+29", GetPeerName(inputBox), "A limit without a text reads as the plain number.");

                numberBox.Minimum = 5;
                numberBox.Maximum = 100;
                Verify.AreEqual("Price Minimum kr 5 Maximum kr 100", GetPeerName(inputBox), "The formatter writes the limits it can write.");
            });
        }

        // Scenario: an app's formatter writes every number that it formats into the name of its NumberBox. Load the NumberBox
        //     with two different limits and a Value, then change Value, both limits and the formatter.
        // Expected: the name of the input TextBox is Value followed by the range, because Value is formatted last. Only after a
        //     limit that leaves Value alone, the limit is the last number, so just the range is checked there.
        // Failure means: a changed name formats the limits again, so the formatter calls itself without an end and the process
        //     dies with a stack overflow. Or the limits are formatted after Value, so a limit stays in the name.
        [TestMethod]
        public void VerifyRangeInInputBoxNameWhenFormatterWritesName()
        {
            NumberBox numberBox = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox { Minimum = 5, Maximum = 20, Value = 7 };
                numberBox.NumberFormatter = new NameWritingFormatter(numberBox);
                Content = numberBox;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var inputBox = TestUtilities.FindDescendents<TextBox>(numberBox).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(inputBox, "The template should contain the InputBox.");
                if (inputBox == null)
                {
                    return;
                }

                Verify.AreEqual("7 kg Minimum5 kg Maximum20 kg", GetPeerName(inputBox), "Loading formats Value after the range.");

                numberBox.Value = 8;
                Verify.AreEqual("8 kg Minimum5 kg Maximum20 kg", GetPeerName(inputBox), "A new Value keeps the range.");

                numberBox.Maximum = 30;
                string name = GetPeerName(inputBox);
                Verify.IsTrue(name.EndsWith(" Minimum5 kg Maximum30 kg", StringComparison.Ordinal), "A new limit changes the range. Name: " + name);

                numberBox.Value = 9;
                Verify.AreEqual("9 kg Minimum5 kg Maximum30 kg", GetPeerName(inputBox), "The next Value is in the name again.");

                numberBox.Minimum = 10;
                Verify.AreEqual("10 kg Minimum10 kg Maximum30 kg", GetPeerName(inputBox), "A limit that changes Value formats Value after the range.");

                numberBox.NumberFormatter = new NameWritingFormatter(numberBox);
                Verify.AreEqual("10 kg Minimum10 kg Maximum30 kg", GetPeerName(inputBox), "A new formatter formats Value after the range.");
            });

            // A formatter that mutates Minimum during FormatLimit must not have its newer limit text overwritten
            // by the outer superseded result.
            NumberBox mutatingMinBox = null;
            RunOnUIThread.Execute(() =>
            {
                mutatingMinBox = new NumberBox { Minimum = 5, Maximum = 20, Value = 15 };
                mutatingMinBox.NumberFormatter = new LimitMutatingFormatter(mutatingMinBox, bumpMaximum: false);
                Content = mutatingMinBox;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var inputBox = TestUtilities.FindDescendents<TextBox>(mutatingMinBox).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(inputBox);
                string name = GetPeerName(inputBox);
                Verify.IsTrue(name.EndsWith(" Minimum12 kg Maximum20 kg", StringComparison.Ordinal),
                    "Re-entrant Minimum mutation during formatting must keep the newer limit text. Name: " + name);
            });

            // A formatter that keeps raising Maximum by 100 on every limit format must not stack overflow.
            NumberBox bumpingMaxBox = null;
            RunOnUIThread.Execute(() =>
            {
                bumpingMaxBox = new NumberBox { Minimum = 0, Maximum = 200, Value = 150 };
                bumpingMaxBox.NumberFormatter = new LimitMutatingFormatter(bumpingMaxBox, bumpMaximum: true, maxBumps: 4);
                Content = bumpingMaxBox;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var inputBox = TestUtilities.FindDescendents<TextBox>(bumpingMaxBox).FirstOrDefault(e => e.Name == "InputBox");
                Verify.IsNotNull(inputBox);
                Verify.AreEqual(600.0, bumpingMaxBox.Maximum, "A formatter that bumps Maximum by 100 four times should leave Maximum at 600.");
                string expectedRange = " Minimum0 Maximum" + bumpingMaxBox.Maximum.ToString(CultureInfo.InvariantCulture);
                string name = GetPeerName(inputBox);
                Verify.IsTrue(name.EndsWith(expectedRange, StringComparison.Ordinal),
                    "Exhausted retries must announce the authoritative Maximum rather than a stale pass. Name: " + name);

                bumpingMaxBox.Value = 160;
                string updatedName = GetPeerName(inputBox);
                Verify.IsTrue(updatedName.EndsWith(expectedRange, StringComparison.Ordinal),
                    "Subsequent value updates must keep the authoritative Maximum. Name: " + updatedName);
            });
        }

        // Scenario: select the Compact spin-button placement, focus the input box, move focus away, and repeat with the
        //     Inline and Hidden placements.
        // Expected: Compact selects the SpinButtonsPopup state on the NumberBox and on its TextBox and opens the up/down
        //     popup while the box has focus, closing it on lost focus; Inline and Hidden never open the popup and select
        //     SpinButtonsVisible / SpinButtonsCollapsed.
        // Failure means: NumberBox::UpdateSpinButtonPlacement no longer maps Compact to the popup state, or
        //     OnNumberBoxGotFocus/OnNumberBoxLostFocus stop opening/closing the compact popup.
        [TestMethod]
        public void VerifyCompactSpinButtonsPopupOpensOnFocusAndClosesOnLostFocus()
        {
            NumberBox numberBox = null;
            Button otherButton = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox { SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Compact };
                otherButton = new Button { Content = "Other" };
                var panel = new StackPanel();
                panel.Children.Add(numberBox);
                panel.Children.Add(otherButton);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            TextBox inputBox = null;
            Popup popup = null;
            // NumberBox opens/closes the popup in its own GotFocus/LostFocus handlers, which the focus manager raises
            // asynchronously after Focus() returns. These handlers are added after the product's (registered in its
            // constructor), so by the time they run the product's handler has run too.
            var gotFocus = new AutoResetEvent(false);
            var lostFocus = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                inputBox = TestUtilities.FindDescendents<TextBox>(numberBox).FirstOrDefault(e => e.Name == "InputBox");
                popup = TestUtilities.FindDescendents<Popup>(numberBox).FirstOrDefault(e => e.Name == "UpDownPopup");
                Verify.IsNotNull(inputBox, "The template should contain the InputBox.");
                Verify.IsNotNull(popup, "The template should contain the UpDownPopup.");
                if (inputBox == null || popup == null)
                {
                    return;
                }

                numberBox.GotFocus += (sender, args) => gotFocus.Set();
                numberBox.LostFocus += (sender, args) => lostFocus.Set();

                Verify.AreEqual("SpinButtonsPopup", GetSpinButtonState(numberBox), "Compact placement selects the popup state on the NumberBox.");
                Verify.AreEqual("SpinButtonsPopup", GetSpinButtonState(inputBox), "Compact placement selects the popup state on the TextBox.");
                Verify.IsFalse(popup.IsOpen, "The popup is closed until the box gets focus.");
            });

            if (inputBox == null || popup == null)
            {
                return;
            }

            Log.Comment("Compact: focusing the box opens the popup, leaving it closes the popup.");
            MoveFocus(inputBox, gotFocus);
            VerifyPopupIsOpen(popup, true, "Focusing a Compact NumberBox opens its spin-button popup.");
            MoveFocus(otherButton, lostFocus);
            VerifyPopupIsOpen(popup, false, "Losing focus closes the popup.");

            Log.Comment("Inline: the popup stays closed.");
            ChangePlacement(numberBox, inputBox, NumberBoxSpinButtonPlacementMode.Inline, "SpinButtonsVisible");
            MoveFocus(inputBox, gotFocus);
            VerifyPopupIsOpen(popup, false, "Inline placement never opens the popup.");
            MoveFocus(otherButton, lostFocus);
            VerifyPopupIsOpen(popup, false, "Inline placement never opens the popup.");

            Log.Comment("Hidden: the popup stays closed.");
            ChangePlacement(numberBox, inputBox, NumberBoxSpinButtonPlacementMode.Hidden, "SpinButtonsCollapsed");
            MoveFocus(inputBox, gotFocus);
            VerifyPopupIsOpen(popup, false, "Hidden placement never opens the popup.");
            MoveFocus(otherButton, lostFocus);
            VerifyPopupIsOpen(popup, false, "Hidden placement never opens the popup.");

            Log.Comment("Back to Compact: the popup opens on the next focus.");
            ChangePlacement(numberBox, inputBox, NumberBoxSpinButtonPlacementMode.Compact, "SpinButtonsPopup");
            MoveFocus(inputBox, gotFocus);
            VerifyPopupIsOpen(popup, true, "Switching back to Compact opens the popup on the next focus.");
            MoveFocus(otherButton, lostFocus);
            VerifyPopupIsOpen(popup, false, "Losing focus closes the popup.");
        }

        // True when 'element' is inside the visual subtree of 'ancestor' (used to tell the NumberBox's own template parts
        // from same-named parts of the nested InputBox TextBox template).
        private static bool IsDescendantOf(DependencyObject element, DependencyObject ancestor)
        {
            for (var parent = VisualTreeHelper.GetParent(element); parent != null; parent = VisualTreeHelper.GetParent(parent))
            {
                if (ReferenceEquals(parent, ancestor))
                {
                    return true;
                }
            }

            return false;
        }

        // The name that a screen reader gets.
        private static string GetPeerName(UIElement element)
        {
            return FrameworkElementAutomationPeer.CreatePeerForElement(element).GetName();
        }

        // Moves focus in one UI-thread action and waits (off the UI thread) until the NumberBox has raised the matching
        // GotFocus/LostFocus event.
        private static void MoveFocus(Control target, AutoResetEvent expectedEvent)
        {
            expectedEvent.Reset();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(target.Focus(FocusState.Programmatic), "The control should take focus.");
            });

            Verify.IsTrue(expectedEvent.WaitOne(DefaultWaitTimeInMS), "The NumberBox should raise the focus event for this focus change.");
            IdleSynchronizer.Wait();
        }

        private static void VerifyPopupIsOpen(Popup popup, bool expectedIsOpen, string message)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedIsOpen, popup.IsOpen, message);
            });
        }

        private static void ChangePlacement(NumberBox numberBox, TextBox inputBox, NumberBoxSpinButtonPlacementMode mode, string expectedState)
        {
            RunOnUIThread.Execute(() =>
            {
                numberBox.SpinButtonPlacementMode = mode;
                Verify.AreEqual(expectedState, GetSpinButtonState(numberBox), mode + " placement selects " + expectedState + " on the NumberBox.");
                Verify.AreEqual(expectedState, GetSpinButtonState(inputBox), mode + " placement selects " + expectedState + " on the TextBox.");
            });
            IdleSynchronizer.Wait();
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

        // The NumberBox and its inner TextBox each have a SpinButtonStates visual state group.
        private static string GetSpinButtonState(Control control)
        {
            var layoutRoot = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            Verify.IsNotNull(layoutRoot, "The control should have a template root.");
            if (layoutRoot == null)
            {
                return null;
            }

            foreach (var group in VisualStateManager.GetVisualStateGroups(layoutRoot))
            {
                if (group.Name == "SpinButtonStates")
                {
                    return group.CurrentState == null ? null : group.CurrentState.Name;
                }
            }

            Verify.Fail("The template root should contain the SpinButtonStates group.");
            return null;
        }

        // A formatter that can format but not parse: not usable as a NumberBox.NumberFormatter.
        private partial class FormatterWithoutParser : INumberFormatter2
        {
            public string FormatInt(long value) => "<" + value.ToString(CultureInfo.InvariantCulture) + ">";

            public string FormatUInt(ulong value) => "<" + value.ToString(CultureInfo.InvariantCulture) + ">";

            public string FormatDouble(double value) => "<" + value.ToString("R", CultureInfo.InvariantCulture) + ">";
        }

        // The same formatter plus parsing: usable as a NumberBox.NumberFormatter.
        private sealed partial class FormatterWithParser : FormatterWithoutParser, INumberParser
        {
            public long? ParseInt(string text)
            {
                return long.TryParse(Unwrap(text), NumberStyles.Integer, CultureInfo.InvariantCulture, out long value) ? value : (long?)null;
            }

            public ulong? ParseUInt(string text)
            {
                return ulong.TryParse(Unwrap(text), NumberStyles.Integer, CultureInfo.InvariantCulture, out ulong value) ? value : (ulong?)null;
            }

            public double? ParseDouble(string text)
            {
                return double.TryParse(Unwrap(text), NumberStyles.Float, CultureInfo.InvariantCulture, out double value) ? value : (double?)null;
            }

            private static string Unwrap(string text)
            {
                text = text.Trim();
                return text.StartsWith("<") && text.EndsWith(">") ? text.Substring(1, text.Length - 2) : text;
            }
        }

        // An app's formatter for kroner that shows no text for 0 and converts to decimal, which can't hold every double.
        private sealed partial class KronerFormatter : INumberFormatter2, INumberParser
        {
            public string FormatInt(long value) => FormatDouble(value);

            public string FormatUInt(ulong value) => FormatDouble(value);

            public string FormatDouble(double value) => value == 0 ? "" : "kr " + ((decimal)value).ToString(CultureInfo.InvariantCulture);

            public long? ParseInt(string text) => null;

            public ulong? ParseUInt(string text) => null;

            public double? ParseDouble(string text) => null;
        }

        // An app's formatter that writes every number it formats into the name of its NumberBox.
        private sealed partial class NameWritingFormatter : INumberFormatter2, INumberParser
        {
            private readonly NumberBox _numberBox;

            public NameWritingFormatter(NumberBox numberBox)
            {
                _numberBox = numberBox;
            }

            public string FormatInt(long value) => FormatDouble(value);

            public string FormatUInt(ulong value) => FormatDouble(value);

            public string FormatDouble(double value)
            {
                string text = value.ToString(CultureInfo.InvariantCulture) + " kg";
                AutomationProperties.SetName(_numberBox, text);
                return text;
            }

            public long? ParseInt(string text) => null;

            public ulong? ParseUInt(string text) => null;

            public double? ParseDouble(string text) => null;
        }

        private sealed partial class LimitMutatingFormatter : INumberFormatter2, INumberParser
        {
            private readonly NumberBox _numberBox;
            private readonly bool _bumpMaximum;
            private readonly int _maxBumps;
            private int _bumpCount;
            private bool _mutatedMinimum;

            public LimitMutatingFormatter(NumberBox numberBox, bool bumpMaximum, int maxBumps = int.MaxValue)
            {
                _numberBox = numberBox;
                _bumpMaximum = bumpMaximum;
                _maxBumps = maxBumps;
            }

            public string FormatInt(long value) => FormatDouble(value);

            public string FormatUInt(ulong value) => FormatDouble(value);

            public string FormatDouble(double value)
            {
                if (!_bumpMaximum && !_mutatedMinimum && value == 5.0)
                {
                    _mutatedMinimum = true;
                    _numberBox.Minimum = 12.0;
                }
                else if (_bumpMaximum && _bumpCount < _maxBumps && value == _numberBox.Maximum)
                {
                    _bumpCount++;
                    _numberBox.Maximum = value + 100.0;
                }

                string text = value.ToString(CultureInfo.InvariantCulture) + " kg";
                AutomationProperties.SetName(_numberBox, text);
                return text;
            }

            public long? ParseInt(string text) => null;

            public ulong? ParseUInt(string text) => null;

            public double? ParseDouble(string text) => null;
        }
    }
}
