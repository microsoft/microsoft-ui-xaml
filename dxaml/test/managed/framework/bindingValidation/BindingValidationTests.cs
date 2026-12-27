// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using Private.Infrastructure;
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Runtime.CompilerServices;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using Windows.Foundation.Collections;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Settings;
using Microsoft.UI.Xaml.Tests.Common;
using DescriptionAttribute = WEX.TestExecution.Markup.DescriptionAttribute;

namespace Microsoft.UI.Xaml.Tests.Framework.BindingValidation
{
    // The expected values come from running the same steps in WPF.
    [TestClass]
    public class BindingValidationTests : XamlTestsBase
    {
        private const string Xmlns = "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("Hosting:Mode", "WPF")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context)
        {
            AssemblySetup.CommonTestClassSetup();
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        // WindowHelper opts in for all tests. Apps have to do that themselves.
        [TestInitialize]
        public void TestSetup()
        {
            UIExecutor.Execute(() => Verify.IsTrue(XamlOptionalChanges.IsChangeEnabled(XamlChangeId.BindingValidation)));
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestServices.WindowHelper.ResetWindowContentAndWaitForIdle();
        }

        [TestMethod]
        [Description("The defaults of the validation settings are those of WPF. Markup and code can set them until the binding is used.")]
        public void BindingSettings()
        {
            UIExecutor.Execute(() =>
            {
                var binding = new Binding();
                Verify.IsTrue(binding.ValidatesOnNotifyDataErrors);
                Verify.IsFalse(binding.ValidatesOnExceptions);
                Verify.IsFalse(binding.NotifyOnValidationError);

                var box = (TextBox)XamlReader.Load(
                    $"<TextBox {Xmlns} Text='{{Binding Name, ValidatesOnNotifyDataErrors=False, ValidatesOnExceptions=True, NotifyOnValidationError=True}}' />");
                binding = box.GetBindingExpression(TextBox.TextProperty).ParentBinding;
                Verify.IsFalse(binding.ValidatesOnNotifyDataErrors);
                Verify.IsTrue(binding.ValidatesOnExceptions);
                Verify.IsTrue(binding.NotifyOnValidationError);
                VerifyThrows(() => binding.ValidatesOnNotifyDataErrors = true);
                VerifyThrows(() => binding.ValidatesOnExceptions = false);
                VerifyThrows(() => binding.NotifyOnValidationError = false);

                VerifyThrows(() => XamlReader.Load($"<TextBox {Xmlns} Text='{{Binding Name, ValidatesOnExceptions=text}}' />"));
            });
        }

        private static void VerifyThrows(Action action)
        {
            Exception exception = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                exception = e;
            }
            Verify.IsNotNull(exception);
        }
    }
}
