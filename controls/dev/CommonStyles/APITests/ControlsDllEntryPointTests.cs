// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;
using Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.XamlTypeInfo;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Tests for the entry points of Microsoft.UI.Xaml.Controls.dll itself: its exported DllGetActivationFactory
    // (controls\dev\dll\dllmain.cpp) and the static/instance members of XamlControlsXamlMetaDataProvider
    // (controls\dev\dll\XamlMetadataProvider.cpp).
    [TestClass]
    public class ControlsDllEntryPointTests : ApiTestBase
    {
        private const string ControlsDllName = "Microsoft.UI.Xaml.Controls.dll";
        // Scenario: call the DLL's exported DllGetActivationFactory with the two package-detector class names
        //           (Microsoft.UI.Private.Controls.FrameworkPackageDetector and .CBSPackageDetector), activate an instance
        //           through each returned factory, and call it with names that only start with a detector name or are unknown.
        // Expected: both detector names are activatable: DllGetActivationFactory succeeds with a non-null factory and
        //           ActivateInstance succeeds with a non-null instance (which class it is does not matter, dllmain.cpp:303).
        //           Names that are not an exact detector name fail with no factory.
        // A failure means: the framework-package detection breadcrumb (activating the detector class) no longer succeeds,
        //           or the special case matches names that are not exactly a detector name.
        [TestMethod]
        [TestProperty("Description", "Verifies DllGetActivationFactory makes the package-detector class names activatable and rejects other names.")]
        public void PackageDetectorClassNamesAreActivatable()
        {
            RunOnUIThreadGuarded(() =>
            {
                IntPtr getActivationFactory = GetDllGetActivationFactoryExport();

                foreach (string detector in new[] {
                    "Microsoft.UI.Private.Controls.FrameworkPackageDetector",
                    "Microsoft.UI.Private.Controls.CBSPackageDetector" })
                {
                    Log.Comment("Activation factory for " + detector);
                    IntPtr factory = GetFactory(getActivationFactory, detector, out int hr);
                    IntPtr instance = IntPtr.Zero;
                    try
                    {
                        Verify.AreEqual(0, hr, detector + ": DllGetActivationFactory HRESULT");
                        Verify.AreNotEqual(IntPtr.Zero, factory, detector + ": factory");
                        if (factory == IntPtr.Zero)
                        {
                            continue;
                        }

                        int activateHr = ActivateInstance(factory, out instance);
                        Verify.AreEqual(0, activateHr, detector + ": ActivateInstance HRESULT");
                        Verify.AreNotEqual(IntPtr.Zero, instance, detector + ": activated instance");
                    }
                    finally
                    {
                        Release(instance);
                        Release(factory);
                    }
                }

                foreach (string other in new[] {
                    "Microsoft.UI.Private.Controls.FrameworkPackageDetectorX",
                    "Microsoft.UI.Private.Controls.CBSPackage",
                    "Microsoft.UI.Private.Controls.NoSuchClass" })
                {
                    IntPtr factory = GetFactory(getActivationFactory, other, out int hr);
                    try
                    {
                        Log.Comment($"DllGetActivationFactory({other}) returned 0x{hr:X8}");
                        Verify.IsTrue(hr < 0, other + ": DllGetActivationFactory fails for a name that is not a detector or a class of the DLL");
                        Verify.AreEqual(IntPtr.Zero, factory, other + ": no factory is returned");
                    }
                    finally
                    {
                        Release(factory);
                    }
                }
            });
        }

        // Scenario: call the static XamlControlsXamlMetaDataProvider.Initialize() twice (the app is already initialized
        //           through its XamlControlsResources), then use a provider instance: GetXmlnsDefinitions, and type lookups of
        //           a controls type and of an unknown name.
        // Expected: Initialize succeeds every time (it is idempotent); the provider declares no XML namespace definitions
        //           (an empty array); after Initialize the provider still resolves Microsoft.UI.Xaml.Controls.InfoBadge to
        //           an activatable type, and returns null for an unknown name.
        // A failure means: the public Initialize entry point throws or breaks the metadata provider, or the provider starts
        //           to declare XML namespace definitions that the XAML parser would apply.
        [TestMethod]
        [TestProperty("Description", "Verifies XamlControlsXamlMetaDataProvider.Initialize is repeatable and the provider declares no xmlns definitions.")]
        public void MetadataProviderInitializeIsRepeatableAndDeclaresNoXmlnsDefinitions()
        {
            RunOnUIThreadGuarded(() =>
            {
                VerifySucceeds(() => XamlControlsXamlMetaDataProvider.Initialize(), "First XamlControlsXamlMetaDataProvider.Initialize()");
                VerifySucceeds(() => XamlControlsXamlMetaDataProvider.Initialize(), "Second XamlControlsXamlMetaDataProvider.Initialize()");

                var provider = new XamlControlsXamlMetaDataProvider();
                XmlnsDefinition[] definitions = null;
                VerifySucceeds(() => definitions = provider.GetXmlnsDefinitions(), "GetXmlnsDefinitions");
                Verify.IsTrue(definitions == null || definitions.Length == 0,
                    "The controls provider declares no XML namespace definitions (count " + (definitions?.Length ?? 0) + ")");

                IXamlType infoBadgeType = null;
                VerifySucceeds(() => infoBadgeType = provider.GetXamlType("Microsoft.UI.Xaml.Controls.InfoBadge"), "GetXamlType(InfoBadge)");
                Verify.IsNotNull(infoBadgeType, "InfoBadge resolves after Initialize");
                if (infoBadgeType != null)
                {
                    Verify.AreEqual("Microsoft.UI.Xaml.Controls.InfoBadge", infoBadgeType.FullName, "FullName of the InfoBadge type");
                    Verify.IsTrue(infoBadgeType.IsConstructible, "InfoBadge is constructible through the metadata provider");
                    object created = null;
                    VerifySucceeds(() => created = infoBadgeType.ActivateInstance(), "ActivateInstance of InfoBadge");
                    Verify.IsTrue(created is InfoBadge, "The metadata provider creates an InfoBadge");
                }

                IXamlType unknownType = null;
                VerifySucceeds(() => unknownType = provider.GetXamlType("Microsoft.UI.Xaml.Controls.NoSuchControl"), "GetXamlType of an unknown name");
                Verify.IsNull(unknownType, "An unknown name does not resolve");
            });
        }

        private static IntPtr GetDllGetActivationFactoryExport()
        {
            // Creating a control guarantees that the controls DLL is loaded in the process.
            Verify.IsNotNull(new InfoBadge(), "A controls type can be created");
            IntPtr module = GetModuleHandleW(ControlsDllName);
            Verify.AreNotEqual(IntPtr.Zero, module, ControlsDllName + " is loaded");
            IntPtr export = NativeLibrary.GetExport(module, "DllGetActivationFactory");
            Verify.AreNotEqual(IntPtr.Zero, export, "DllGetActivationFactory is exported");
            return export;
        }

        private static unsafe IntPtr GetFactory(IntPtr getActivationFactory, string className, out int hr)
        {
            IntPtr classId = IntPtr.Zero;
            IntPtr factory = IntPtr.Zero;
            try
            {
                Verify.AreEqual(0, WindowsCreateString(className, className.Length, out classId), "WindowsCreateString " + className);
                hr = ((delegate* unmanaged<IntPtr, IntPtr*, int>)getActivationFactory)(classId, &factory);
                return factory;
            }
            finally
            {
                if (classId != IntPtr.Zero)
                {
                    WindowsDeleteString(classId);
                }
            }
        }

        // IActivationFactory: slot 6 ActivateInstance.
        private static unsafe int ActivateInstance(IntPtr factory, out IntPtr instance)
        {
            IntPtr* vtable = *(IntPtr**)factory;
            IntPtr result = IntPtr.Zero;
            int hr = ((delegate* unmanaged<IntPtr, IntPtr*, int>)vtable[6])(factory, &result);
            instance = result;
            return hr;
        }

        private static void Release(IntPtr unknown)
        {
            if (unknown != IntPtr.Zero)
            {
                Marshal.Release(unknown);
            }
        }

        // Runs the body on the UI thread; a product exception fails the test instead of escaping the UI thread.
        private static void RunOnUIThreadGuarded(Action body)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }

        // A product call that must succeed: an exception fails the test here instead of escaping the UI thread.
        private static void VerifySucceeds(Action action, string context)
        {
            Exception caught = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                caught = e;
            }
            Verify.IsNull(caught, context + " succeeds" + (caught == null ? "" : $" (threw {caught.GetType().Name} 0x{caught.HResult:X8})"));
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr GetModuleHandleW(string moduleName);

        [DllImport("combase.dll", CharSet = CharSet.Unicode)]
        private static extern int WindowsCreateString(string sourceString, int length, out IntPtr hstring);

        [DllImport("combase.dll")]
        private static extern int WindowsDeleteString(IntPtr hstring);
    }
}
