// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Windows.Input;

using MUXControlsTestApp.Utilities;

using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;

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
        [Description("Verifies AccentSplitButton theme resources exist and resolve to Brushes in all themes.")]
        public void VerifyAccentSplitButtonThemeResources()
        {
            RunOnUIThread.Execute(() =>
            {
                var resources = new XamlControlsResources();
                Verify.IsTrue(resources.ContainsKey("AccentSplitButtonStyle"),
                    "XamlControlsResources should contain 'AccentSplitButtonStyle'.");
                Verify.IsTrue(resources["AccentSplitButtonStyle"] is Style,
                    "Resource 'AccentSplitButtonStyle' should resolve to a Style.");

                string[] themeKeys = { "Default", "Light", "HighContrast" };
                string[] brushKeys =
                {
                    "AccentSplitButtonBackgroundChecked",
                    "AccentSplitButtonForegroundDisabled",
                    "AccentSplitButtonBorderBrushDivider"
                };

                foreach (string themeKey in themeKeys)
                {
                    var themeDictionary = resources.ThemeDictionaries[themeKey] as ResourceDictionary;
                    Verify.IsNotNull(themeDictionary, $"Theme dictionary '{themeKey}' should exist.");

                    foreach (string brushKey in brushKeys)
                    {
                        Verify.IsTrue(themeDictionary.ContainsKey(brushKey),
                            $"Theme dictionary '{themeKey}' should contain '{brushKey}'.");
                        Verify.IsTrue(themeDictionary[brushKey] is Brush,
                            $"Resource '{brushKey}' in '{themeKey}' should resolve to a Brush.");
                    }
                }
            });
        }

        [TestMethod]
        [Description("Verifies AccentSplitButtonStyle resolves via StaticResource and handles Disabled, PointerOver, and Checked visual states.")]
        public void VerifyAccentSplitButtonStyleVisualStates()
        {
            ToggleSplitButton toggleSplitButton = null;
            Grid primaryBackgroundGrid = null;
            Grid secondaryBackgroundGrid = null;
            Grid dividerBackgroundGrid = null;
            Grid primaryButtonBorder = null;
            Grid secondaryButtonBorder = null;

            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                          <SplitButton x:Name='AccentSplitButton' Content='Accent' Style='{StaticResource AccentSplitButtonStyle}' />
                          <ToggleSplitButton x:Name='AccentToggleSplitButton' Content='Accent' Style='{StaticResource AccentSplitButtonStyle}' />
                      </StackPanel>");

                var splitButton = (SplitButton)root.FindName("AccentSplitButton");
                toggleSplitButton = (ToggleSplitButton)root.FindName("AccentToggleSplitButton");
                Verify.IsNotNull(splitButton.Style, "AccentSplitButtonStyle should resolve via StaticResource on SplitButton.");
                Verify.IsNotNull(toggleSplitButton.Style, "AccentSplitButtonStyle should resolve via StaticResource on ToggleSplitButton.");

                Content = root;
                Content.UpdateLayout();

                Verify.IsNotNull(VisualTreeUtils.FindVisualChildByName(splitButton, "PrimaryBackgroundGrid") as Grid);

                primaryBackgroundGrid = VisualTreeUtils.FindVisualChildByName(toggleSplitButton, "PrimaryBackgroundGrid") as Grid;
                secondaryBackgroundGrid = VisualTreeUtils.FindVisualChildByName(toggleSplitButton, "SecondaryBackgroundGrid") as Grid;
                dividerBackgroundGrid = VisualTreeUtils.FindVisualChildByName(toggleSplitButton, "DividerBackgroundGrid") as Grid;
                primaryButtonBorder = VisualTreeUtils.FindVisualChildByName(toggleSplitButton, "PrimaryButtonBorder") as Grid;
                secondaryButtonBorder = VisualTreeUtils.FindVisualChildByName(toggleSplitButton, "SecondaryButtonBorder") as Grid;

                Verify.IsNotNull(primaryBackgroundGrid);
                Verify.IsNotNull(secondaryBackgroundGrid);
                Verify.IsNotNull(dividerBackgroundGrid);
                Verify.IsNotNull(primaryButtonBorder);
                Verify.IsNotNull(secondaryButtonBorder);

                // Transition to Disabled: must not throw and background grids must be transparent to avoid double-blending.
                Verify.IsTrue(VisualStateManager.GoToState(toggleSplitButton, "Disabled", false));
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var primaryDisabledBg = primaryBackgroundGrid.Background as SolidColorBrush;
                var secondaryDisabledBg = secondaryBackgroundGrid.Background as SolidColorBrush;
                Verify.IsNotNull(primaryDisabledBg);
                Verify.IsNotNull(secondaryDisabledBg);
                Verify.AreEqual(Colors.Transparent, primaryDisabledBg.Color,
                    "PrimaryBackgroundGrid should be Transparent in Disabled state.");
                Verify.AreEqual(Colors.Transparent, secondaryDisabledBg.Color,
                    "SecondaryBackgroundGrid should be Transparent in Disabled state.");

                // Return to Normal and verify Checked state and PointerOver border targets.
                Verify.IsTrue(VisualStateManager.GoToState(toggleSplitButton, "Normal", false));
                toggleSplitButton.IsChecked = true;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(primaryBackgroundGrid.Background, "PrimaryBackgroundGrid should have a brush in Checked state.");
                Verify.IsNotNull(secondaryBackgroundGrid.Background, "SecondaryBackgroundGrid should have a brush in Checked state.");
                Verify.IsNotNull(dividerBackgroundGrid.Background, "DividerBackgroundGrid should have a brush in Checked state.");

                Verify.IsTrue(VisualStateManager.GoToState(toggleSplitButton, "PrimaryPointerOver", false));
                Verify.IsNotNull(primaryButtonBorder.BorderBrush);

                Verify.IsTrue(VisualStateManager.GoToState(toggleSplitButton, "SecondaryPointerOver", false));
                Verify.IsNotNull(secondaryButtonBorder.BorderBrush);
            });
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
