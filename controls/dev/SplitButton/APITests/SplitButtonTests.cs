// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Windows.Input;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Common;
using System.Linq;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class SplitButtonTests : ApiTestBase
    {
        [TestMethod]
        [Description("Verifies SplitButton default properties.")]
        public void VerifyDefaultsAndBasicSetting()
        {
            SplitButton splitButton = null;
            Flyout flyout = null;
            TestCommand command = null;
            int parameter = 0;

            RunOnUIThread.Execute(() =>
            {
                flyout = new Flyout();
                command = new TestCommand();

                splitButton = new SplitButton();
                Verify.IsNotNull(splitButton);

                // Verify Defaults
                Verify.IsNull(splitButton.Flyout);
                Verify.IsNull(splitButton.Command);
                Verify.IsNull(splitButton.CommandParameter);

                // Verify basic setters
                splitButton.Flyout = flyout;
                splitButton.Command = command;
                splitButton.CommandParameter = parameter;
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(splitButton.Flyout, flyout);
                Verify.AreEqual(splitButton.Command, command);
                Verify.AreEqual(splitButton.CommandParameter, parameter);
            });
        }

        [TestMethod]
        [Description("Verifies ToggleSplitButton IsChecked property.")]
        public void VerifyIsCheckedProperty()
        {
            RunOnUIThread.Execute(() =>
            {
                ToggleSplitButton toggleSplitButton = new ToggleSplitButton();

                Verify.IsFalse(toggleSplitButton.IsChecked, "ToggleSplitButton is not unchecked");

                toggleSplitButton.SetValue(ToggleSplitButton.IsCheckedProperty, true);

                bool isChecked = (bool)toggleSplitButton.GetValue(ToggleSplitButton.IsCheckedProperty);
                Verify.IsTrue(isChecked, "ToggleSplitButton is not checked");
            });
        }

        [TestMethod]
        [Description("Verifies that the inner buttons of every SplitButton and ToggleSplitButton share one Style.")]
        public void VerifyInnerButtonsShareOneStyle()
        {
            SplitButton splitButton1 = null;
            SplitButton splitButton2 = null;
            ToggleSplitButton toggleSplitButton = null;

            RunOnUIThread.Execute(() =>
            {
                splitButton1 = new SplitButton() { Content = "One" };
                splitButton2 = new SplitButton() { Content = "Two" };
                toggleSplitButton = new ToggleSplitButton() { Content = "Three" };
                var panel = new StackPanel();
                panel.Children.Add(splitButton1);
                panel.Children.Add(splitButton2);
                panel.Children.Add(toggleSplitButton);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var primary1 = VisualTreeUtils.FindVisualChildByName(splitButton1, "PrimaryButton") as Button;
                var secondary1 = VisualTreeUtils.FindVisualChildByName(splitButton1, "SecondaryButton") as Button;
                var primary2 = VisualTreeUtils.FindVisualChildByName(splitButton2, "PrimaryButton") as Button;
                var primaryToggle = VisualTreeUtils.FindVisualChildByName(toggleSplitButton, "PrimaryButton") as Button;

                Verify.IsNotNull(primary1.Style, "The inner buttons have an explicit style.");
                Verify.AreSame(primary1.Style, secondary1.Style);
                Verify.AreSame(primary1.Style, primary2.Style, "Two SplitButtons share the inner-button style.");
                Verify.AreSame(primary1.Style, primaryToggle.Style, "ToggleSplitButton uses the same style.");
            });
        }

        [TestMethod]
        [Description("Verifies IsEnabled changes immediately update SplitButton visual states.")]
        public void VerifyIsEnabledChangeUpdatesVisualState()
        {
            VerifyIsEnabledChangeUpdatesVisualStateHelper();
        }

        [TestMethod]
        [Description("Verifies IsEnabled changes immediately update SplitButton visual states with legacy styles.")]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false}")]
        public void VerifyIsEnabledChangeUpdatesVisualStateWithLegacyStyles()
        {
            VerifyIsEnabledChangeUpdatesVisualStateHelper();
        }

        private void VerifyIsEnabledChangeUpdatesVisualStateHelper()
        {
            ToggleSplitButton checkedToggleSplitButton = null;
            SplitButton disabledSplitButton = null;
            ToggleSplitButton commandBarToggleSplitButton = null;
            VisualStateGroup toggleSplitButtonCommonStates = null;
            VisualStateGroup splitButtonCommonStates = null;
            VisualStateGroup commandBarSplitButtonCommonStates = null;

            RunOnUIThread.Execute(() =>
            {
                checkedToggleSplitButton = new ToggleSplitButton
                {
                    IsChecked = true,
                };
                disabledSplitButton = new SplitButton
                {
                    IsEnabled = false,
                };
                commandBarToggleSplitButton = new ToggleSplitButton
                {
                    IsChecked = true,
                    Style = (Style)Application.Current.Resources["SplitButtonCommandBarStyle"],
                };

                var panel = new StackPanel();
                panel.Children.Add(checkedToggleSplitButton);
                panel.Children.Add(disabledSplitButton);
                panel.Children.Add(commandBarToggleSplitButton);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                toggleSplitButtonCommonStates = GetCommonStates(checkedToggleSplitButton);
                splitButtonCommonStates = GetCommonStates(disabledSplitButton);
                commandBarSplitButtonCommonStates = GetCommonStates(commandBarToggleSplitButton);

                var disabledBackgroundColor = GetResourceColor("SplitButtonBackgroundDisabled");
                var disabledForegroundColor = GetResourceColor("SplitButtonForegroundDisabled");
                var checkedDisabledBackgroundColor = GetResourceColor("SplitButtonBackgroundCheckedDisabled");
                var checkedDisabledForegroundColor = GetResourceColor("SplitButtonForegroundCheckedDisabled");
                var commandBarDisabledBackgroundColor = GetResourceColor("AppBarButtonBackgroundDisabled");
                var commandBarDisabledForegroundColor = GetResourceColor("AppBarButtonForegroundDisabled");
                var commandBarCheckedDisabledBackgroundColor = GetResourceColor("AppBarToggleButtonBackgroundCheckedDisabled");

                var xamlControlsResources = Application.Current.Resources.MergedDictionaries.OfType<XamlControlsResources>().First();
                foreach (var themeKey in new[] { "Default", "Light", "HighContrast" })
                {
                    var themeDictionary = (ResourceDictionary)xamlControlsResources.ThemeDictionaries[themeKey];
                    Verify.IsTrue(themeDictionary["SplitButtonForegroundCheckedDisabled"] is Brush,
                        $"SplitButtonForegroundCheckedDisabled should resolve to a Brush in {themeKey} theme.");
                }

                Verify.IsTrue(toggleSplitButtonCommonStates.States.Any(state => state.Name == "CheckedDisabled"));
                Verify.AreEqual("Checked", toggleSplitButtonCommonStates.CurrentState.Name);
                Verify.AreEqual("Disabled", splitButtonCommonStates.CurrentState.Name);
                Verify.AreEqual("Checked", commandBarSplitButtonCommonStates.CurrentState.Name);

                VerifySplitButtonDisabledBrushes(disabledSplitButton, disabledBackgroundColor, disabledForegroundColor);

                checkedToggleSplitButton.IsEnabled = false;
                Verify.AreEqual("CheckedDisabled", toggleSplitButtonCommonStates.CurrentState.Name);
                Verify.IsTrue(checkedToggleSplitButton.IsChecked);
                VerifySplitButtonDisabledBrushes(checkedToggleSplitButton, checkedDisabledBackgroundColor, checkedDisabledForegroundColor);

                commandBarToggleSplitButton.IsEnabled = false;
                Verify.AreEqual("CheckedDisabled", commandBarSplitButtonCommonStates.CurrentState.Name);
                VerifySplitButtonDisabledBrushes(commandBarToggleSplitButton, commandBarCheckedDisabledBackgroundColor, checkedDisabledForegroundColor);

                commandBarToggleSplitButton.IsChecked = false;
                Verify.AreEqual("Disabled", commandBarSplitButtonCommonStates.CurrentState.Name);
                VerifySplitButtonDisabledBrushes(commandBarToggleSplitButton, commandBarDisabledBackgroundColor, commandBarDisabledForegroundColor);

                disabledSplitButton.IsEnabled = true;
                Verify.AreEqual("Normal", splitButtonCommonStates.CurrentState.Name);
                Verify.IsTrue(disabledSplitButton.IsEnabled);

                checkedToggleSplitButton.IsEnabled = true;
                Verify.AreEqual("Checked", toggleSplitButtonCommonStates.CurrentState.Name);

                commandBarToggleSplitButton.IsEnabled = true;
                Verify.AreEqual("Normal", commandBarSplitButtonCommonStates.CurrentState.Name);
            });
        }

        private static Windows.UI.Color GetResourceColor(string resourceKey)
        {
            var resource = Application.Current.Resources[resourceKey];
            if (resource is SolidColorBrush brush)
            {
                return brush.Color;
            }
            if (resource is Windows.UI.Color color)
            {
                return color;
            }

            Verify.Fail($"{resourceKey} should resolve to a SolidColorBrush or Color.");
            return default;
        }

        private static void VerifySplitButtonDisabledBrushes(SplitButton splitButton, Windows.UI.Color expectedBackground, Windows.UI.Color expectedForeground)
        {
            var primaryBackgroundGrid = splitButton.FindVisualChildByName("PrimaryBackgroundGrid") as Grid;
            var secondaryBackgroundGrid = splitButton.FindVisualChildByName("SecondaryBackgroundGrid") as Grid;
            var primaryButton = splitButton.FindVisualChildByName("PrimaryButton") as Button;
            var secondaryButton = splitButton.FindVisualChildByName("SecondaryButton") as Button;
            Verify.IsNotNull(primaryBackgroundGrid);
            Verify.IsNotNull(secondaryBackgroundGrid);
            Verify.IsNotNull(primaryButton);
            Verify.IsNotNull(secondaryButton);

            Verify.AreEqual(expectedBackground, ((SolidColorBrush)primaryBackgroundGrid.Background).Color);
            Verify.AreEqual(expectedBackground, ((SolidColorBrush)secondaryBackgroundGrid.Background).Color);
            Verify.AreEqual(expectedForeground, ((SolidColorBrush)primaryButton.Foreground).Color);
            Verify.AreEqual(expectedForeground, ((SolidColorBrush)secondaryButton.Foreground).Color);

            var primaryInnerRootGrid = primaryButton.FindVisualChildByName("RootGrid") as Grid;
            var primaryInnerContentPresenter = primaryButton.FindVisualChildByName("ContentPresenter") as ContentPresenter;
            Verify.IsNotNull(primaryInnerRootGrid);
            Verify.IsNotNull(primaryInnerContentPresenter);
            Verify.AreEqual(Microsoft.UI.Colors.Transparent, ((SolidColorBrush)primaryInnerRootGrid.Background).Color);
            Verify.AreEqual(expectedForeground, ((SolidColorBrush)primaryInnerContentPresenter.Foreground).Color);
        }

        private static VisualStateGroup GetCommonStates(Control control)
        {
            var layoutRoot = (FrameworkElement)VisualTreeHelper.GetChild(control, 0);
            return VisualStateManager.GetVisualStateGroups(layoutRoot).Single(group => group.Name == "CommonStates");
        }
    }


    // CanExecuteChanged is never used -- that's ok, disable the compiler warning.
#pragma warning disable CS0067
    public class TestCommand : ICommand
    {
        public event EventHandler CanExecuteChanged;

        public TestCommand()
        {
        }

        public bool CanExecute(object o)
        {
            return true;
        }

        public void Execute(object o) {}
    }
    #pragma warning restore CS0067
}
