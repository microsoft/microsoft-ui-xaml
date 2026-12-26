// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System;
using System.Runtime.InteropServices;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Tests.Common;
using XamlControls = Microsoft.UI.Xaml.Controls;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class SymbolIconDerivationTests : XamlTestsBase
    {
        private sealed class DerivedSymbolIcon : XamlControls.SymbolIcon
        {
            public DerivedSymbolIcon() { }
            public DerivedSymbolIcon(XamlControls.Symbol symbol) : base(symbol) { }
        }

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context) => XamlTestsBase.SetupBase(context);

        [ClassCleanup]
        public void ClassCleanup() => base.CommonClassCleanup();

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int RoGetActivationFactory(IntPtr activatableClassId, ref Guid iid, out IntPtr factory);

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int WindowsCreateString([MarshalAs(UnmanagedType.LPWStr)] string sourceString, uint length, out IntPtr hstring);

        [DllImport("combase.dll", ExactSpelling = true)]
        private static extern int WindowsDeleteString(IntPtr hstring);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int CreateLegacySymbolIcon(IntPtr factory, XamlControls.Symbol symbol, out IntPtr instance);

        [TestMethod]
        public void LegacySymbolFactoryRemainsCallable()
        {
            UIExecutor.Execute(() =>
            {
                const string className = "Microsoft.UI.Xaml.Controls.SymbolIcon";
                var iid = new Guid("d4430447-567c-5aad-996a-a547774e2c3c");
                IntPtr name = IntPtr.Zero;
                IntPtr factory = IntPtr.Zero;
                IntPtr instance = IntPtr.Zero;
                try
                {
                    Marshal.ThrowExceptionForHR(WindowsCreateString(className, (uint)className.Length, out name));
                    Marshal.ThrowExceptionForHR(RoGetActivationFactory(name, ref iid, out factory));
                    IntPtr vtable = Marshal.ReadIntPtr(factory);
                    var create = Marshal.GetDelegateForFunctionPointer<CreateLegacySymbolIcon>(Marshal.ReadIntPtr(vtable, 6 * IntPtr.Size));
                    Marshal.ThrowExceptionForHR(create(factory, XamlControls.Symbol.Accept, out instance));
                    Verify.AreNotEqual(IntPtr.Zero, instance);
                }
                finally
                {
                    if (instance != IntPtr.Zero) Marshal.Release(instance);
                    if (factory != IntPtr.Zero) Marshal.Release(factory);
                    if (name != IntPtr.Zero) WindowsDeleteString(name);
                }
            });
        }

        [TestMethod]
        public void CanDeriveFromSymbolIcon()
        {
            UIExecutor.Execute(() =>
            {
                var icon = new DerivedSymbolIcon { Symbol = XamlControls.Symbol.Accept };
                Verify.AreEqual(XamlControls.Symbol.Accept, icon.Symbol);
                var parameterizedIcon = new DerivedSymbolIcon(XamlControls.Symbol.Accept);
                Verify.AreEqual(XamlControls.Symbol.Accept, parameterizedIcon.Symbol);
            });
        }
    }
}
