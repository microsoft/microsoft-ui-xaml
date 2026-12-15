// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Windows.Input;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Controls;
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
