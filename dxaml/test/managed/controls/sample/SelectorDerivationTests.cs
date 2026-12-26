// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Tests.Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using XamlPrimitives = Microsoft.UI.Xaml.Controls.Primitives;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class SelectorDerivationTests : XamlTestsBase
    {
        private sealed class DerivedSelector : XamlPrimitives.Selector
        {
        }

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context) => XamlTestsBase.SetupBase(context);

        [ClassCleanup]
        public void Cleanup() => base.CommonClassCleanup();

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int RoGetActivationFactory(IntPtr activatableClassId, ref Guid iid, out IntPtr factory);

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int WindowsCreateString([MarshalAs(UnmanagedType.LPWStr)] string sourceString, uint length, out IntPtr hstring);

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int WindowsDeleteString(IntPtr hstring);

        [TestMethod]
        public void LegacyEmptyFactoryRemainsQueryable()
        {
            UIExecutor.Execute(() =>
            {
                const string className = "Microsoft.UI.Xaml.Controls.Primitives.Selector";
                var iid = new Guid("21a42024-af07-58f9-8789-848d3324d901");
                IntPtr name = IntPtr.Zero;
                IntPtr factory = IntPtr.Zero;
                try
                {
                    Marshal.ThrowExceptionForHR(WindowsCreateString(className, (uint)className.Length, out name));
                    Marshal.ThrowExceptionForHR(RoGetActivationFactory(name, ref iid, out factory));
                    Verify.AreNotEqual(IntPtr.Zero, factory);
                }
                finally
                {
                    if (factory != IntPtr.Zero) Marshal.Release(factory);
                    if (name != IntPtr.Zero) WindowsDeleteString(name);
                }
            });
        }

        [TestMethod]
        public void CanDerive()
        {
            UIExecutor.Execute(() =>
            {
                var selector = new DerivedSelector
                {
                    SelectedIndex = -1
                };

                Verify.AreEqual(-1, selector.SelectedIndex);

                selector.Template = (ControlTemplate)XamlReader.Load(
                    "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ItemsControl'><ItemsPresenter/></ControlTemplate>");
                selector.Items.Add("First");
                selector.Items.Add("Second");
                var previousContent = TestServices.WindowHelper.WindowContent;
                try
                {
                    TestServices.WindowHelper.WindowContent = selector;
                    selector.UpdateLayout();
                    Verify.IsNotNull(selector.ContainerFromIndex(0));
                    selector.SelectedIndex = 0;
                    Verify.AreEqual("First", selector.SelectedItem);
                    selector.Items.RemoveAt(0);
                    selector.UpdateLayout();
                    Verify.AreEqual(1, selector.Items.Count);
                }
                finally
                {
                    TestServices.WindowHelper.WindowContent = previousContent;
                }
            });
        }
    }
}
