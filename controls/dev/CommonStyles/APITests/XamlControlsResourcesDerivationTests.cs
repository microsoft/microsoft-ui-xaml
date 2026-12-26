// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class XamlControlsResourcesDerivationTests : ApiTestBase
    {
        private sealed class DerivedXamlControlsResources : XamlControlsResources
        {
        }

        [TestMethod]
        public void CanDeriveFromXamlControlsResources()
        {
            RunOnUIThread.Execute(() =>
            {
                var resources = new DerivedXamlControlsResources();
                Verify.IsNotNull(resources["TreeViewItemMinHeight"]);
                resources["DerivedResourcesTestKey"] = "derived";

                var element = new Border();
                element.Resources.MergedDictionaries.Add(resources);
                Verify.AreEqual("derived", element.Resources["DerivedResourcesTestKey"]);
                Verify.IsNotNull(element.Resources["TreeViewItemMinHeight"]);
            });
        }

        [TestMethod]
        public void LegacyDefaultActivationStillWorks()
        {
            RunOnUIThread.Execute(() =>
            {
                const string className = "Microsoft.UI.Xaml.Controls.XamlControlsResources";
                Guid iid = new Guid("00000035-0000-0000-C000-000000000046"); // IActivationFactory
                IntPtr classId = IntPtr.Zero;
                IntPtr factory = IntPtr.Zero;
                IntPtr instance = IntPtr.Zero;
                try
                {
                    Marshal.ThrowExceptionForHR(WindowsCreateString(className, className.Length, out classId));
                    Marshal.ThrowExceptionForHR(RoGetActivationFactory(classId, ref iid, out factory));
                    Verify.AreNotEqual(IntPtr.Zero, factory);
                    // Slot 6 is IActivationFactory::ActivateInstance, the ABI used by old projections.
                    IntPtr vtable = Marshal.ReadIntPtr(factory);
                    var activate = Marshal.GetDelegateForFunctionPointer<ActivateInstanceDelegate>(Marshal.ReadIntPtr(vtable, 6 * IntPtr.Size));
                    Marshal.ThrowExceptionForHR(activate(factory, out instance));
                    Verify.AreNotEqual(IntPtr.Zero, instance);
                }
                finally
                {
                    if (instance != IntPtr.Zero) Marshal.Release(instance);
                    if (factory != IntPtr.Zero) Marshal.Release(factory);
                    if (classId != IntPtr.Zero) WindowsDeleteString(classId);
                }
            });
        }

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int ActivateInstanceDelegate(IntPtr factory, out IntPtr instance);

        [DllImport("combase.dll", CharSet = CharSet.Unicode)]
        private static extern int WindowsCreateString(string sourceString, int length, out IntPtr hstring);

        [DllImport("combase.dll")]
        private static extern int WindowsDeleteString(IntPtr hstring);

        [DllImport("combase.dll")]
        private static extern int RoGetActivationFactory(IntPtr classId, ref Guid iid, out IntPtr factory);
    }
}
