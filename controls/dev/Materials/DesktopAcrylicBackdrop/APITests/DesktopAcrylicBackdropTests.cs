// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Threading;
using Common;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class DesktopAcrylicBackdropTests : ApiTestBase
    {
        [TestMethod]
        public void CanInstantiateDesktopAcrylicBackdrop()
        {
            RunOnUIThread.Execute(() =>
            {
                var backdrop = new DesktopAcrylicBackdrop();
                Verify.IsNotNull(backdrop, "DesktopAcrylicBackdrop should be instantiable");
            });
        }

#if MUX_PRERELEASE
        [TestMethod]
        public void VerifyDefaultKindValue()
        {
            RunOnUIThread.Execute(() =>
            {
                var backdrop = new DesktopAcrylicBackdrop();
                Verify.AreEqual(DesktopAcrylicKind.Default, backdrop.Kind, "Default Kind should be DesktopAcrylicKind.Default");
                Verify.IsNotNull(DesktopAcrylicBackdrop.KindProperty, "KindProperty should not be null");
                Verify.AreEqual(DesktopAcrylicKind.Default, backdrop.GetValue(DesktopAcrylicBackdrop.KindProperty), "KindProperty default value should be DesktopAcrylicKind.Default");
            });
        }

        [TestMethod]
        public void VerifyKindMarkupParsing()
        {
            RunOnUIThread.Execute(() =>
            {
                var defaultImplicit = XamlReader.Load(
                    "<DesktopAcrylicBackdrop xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />") as DesktopAcrylicBackdrop;
                Verify.IsNotNull(defaultImplicit, "DesktopAcrylicBackdrop should parse from XAML without Kind attribute");
                Verify.AreEqual(DesktopAcrylicKind.Default, defaultImplicit.Kind, "Omitted Kind attribute should default to DesktopAcrylicKind.Default");

                var defaultExplicit = XamlReader.Load(
                    "<DesktopAcrylicBackdrop xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Kind='Default' />") as DesktopAcrylicBackdrop;
                Verify.IsNotNull(defaultExplicit, "DesktopAcrylicBackdrop with Kind='Default' should parse from XAML");
                Verify.AreEqual(DesktopAcrylicKind.Default, defaultExplicit.Kind, "Kind='Default' should parse to DesktopAcrylicKind.Default");

                var baseKind = XamlReader.Load(
                    "<DesktopAcrylicBackdrop xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Kind='Base' />") as DesktopAcrylicBackdrop;
                Verify.IsNotNull(baseKind, "DesktopAcrylicBackdrop with Kind='Base' should parse from XAML");
                Verify.AreEqual(DesktopAcrylicKind.Base, baseKind.Kind, "Kind='Base' should parse to DesktopAcrylicKind.Base");

                var thinKind = XamlReader.Load(
                    "<DesktopAcrylicBackdrop xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Kind='Thin' />") as DesktopAcrylicBackdrop;
                Verify.IsNotNull(thinKind, "DesktopAcrylicBackdrop with Kind='Thin' should parse from XAML");
                Verify.AreEqual(DesktopAcrylicKind.Thin, thinKind.Kind, "Kind='Thin' should parse to DesktopAcrylicKind.Thin");

                var backdropElement = XamlReader.Load(
                    "<SystemBackdropElement xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                    "  <SystemBackdropElement.SystemBackdrop>" +
                    "    <DesktopAcrylicBackdrop Kind='Thin' />" +
                    "  </SystemBackdropElement.SystemBackdrop>" +
                    "</SystemBackdropElement>") as SystemBackdropElement;
                Verify.IsNotNull(backdropElement, "SystemBackdropElement with DesktopAcrylicBackdrop should parse from XAML");
                var nestedBackdrop = backdropElement.SystemBackdrop as DesktopAcrylicBackdrop;
                Verify.IsNotNull(nestedBackdrop, "Nested SystemBackdrop should be DesktopAcrylicBackdrop");
                Verify.AreEqual(DesktopAcrylicKind.Thin, nestedBackdrop.Kind, "Nested DesktopAcrylicBackdrop Kind should be DesktopAcrylicKind.Thin");
            });
        }

        [TestMethod]
        public void VerifyKindRuntimeUpdates()
        {
            RunOnUIThread.Execute(() =>
            {
                var backdrop = new DesktopAcrylicBackdrop();
                int propertyChangedCount = 0;

                long callbackToken = backdrop.RegisterPropertyChangedCallback(
                    DesktopAcrylicBackdrop.KindProperty,
                    (sender, dp) =>
                    {
                        Verify.AreEqual(DesktopAcrylicBackdrop.KindProperty, dp);
                        propertyChangedCount++;
                    });

                try
                {
                    backdrop.Kind = DesktopAcrylicKind.Base;
                    Verify.AreEqual(DesktopAcrylicKind.Base, backdrop.Kind);
                    Verify.AreEqual(DesktopAcrylicKind.Base, backdrop.GetValue(DesktopAcrylicBackdrop.KindProperty));
                    Verify.AreEqual(1, propertyChangedCount);

                    backdrop.Kind = DesktopAcrylicKind.Thin;
                    Verify.AreEqual(DesktopAcrylicKind.Thin, backdrop.Kind);
                    Verify.AreEqual(DesktopAcrylicKind.Thin, backdrop.GetValue(DesktopAcrylicBackdrop.KindProperty));
                    Verify.AreEqual(2, propertyChangedCount);

                    backdrop.Kind = DesktopAcrylicKind.Default;
                    Verify.AreEqual(DesktopAcrylicKind.Default, backdrop.Kind);
                    Verify.AreEqual(DesktopAcrylicKind.Default, backdrop.GetValue(DesktopAcrylicBackdrop.KindProperty));
                    Verify.AreEqual(3, propertyChangedCount);

                    backdrop.SetValue(DesktopAcrylicBackdrop.KindProperty, DesktopAcrylicKind.Thin);
                    Verify.AreEqual(DesktopAcrylicKind.Thin, backdrop.Kind);
                    Verify.AreEqual(4, propertyChangedCount);

                    backdrop.ClearValue(DesktopAcrylicBackdrop.KindProperty);
                    Verify.AreEqual(DesktopAcrylicKind.Default, backdrop.Kind);
                    Verify.AreEqual(5, propertyChangedCount);
                }
                finally
                {
                    backdrop.UnregisterPropertyChangedCallback(DesktopAcrylicBackdrop.KindProperty, callbackToken);
                }
            });
        }

        [TestMethod]
        public void VerifyKindRuntimeUpdateWhenConnectedToWindow()
        {
            if (!DesktopAcrylicController.IsSupported())
            {
                Log.Comment("DesktopAcrylicController is not supported on this environment; skipping connected window test.");
                return;
            }

            Window window = null;
            DesktopAcrylicBackdrop backdrop = null;
            var loadedEvent = new AutoResetEvent(false);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    backdrop = new DesktopAcrylicBackdrop { Kind = DesktopAcrylicKind.Thin };
                    var rootGrid = new Grid();
                    rootGrid.Loaded += (sender, args) => loadedEvent.Set();

                    window = new Window
                    {
                        Title = "DesktopAcrylicBackdrop Kind Test",
                        SystemBackdrop = backdrop,
                        Content = rootGrid
                    };
                    window.Activate();
                });

                Verify.IsTrue(loadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for test window content to load.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(DesktopAcrylicKind.Thin, backdrop.Kind, "Initial connected Kind should be Thin");

                    backdrop.Kind = DesktopAcrylicKind.Base;
                    Verify.AreEqual(DesktopAcrylicKind.Base, backdrop.Kind, "Updated connected Kind should be Base");

                    backdrop.Kind = DesktopAcrylicKind.Default;
                    Verify.AreEqual(DesktopAcrylicKind.Default, backdrop.Kind, "Updated connected Kind should be Default");

                    backdrop.Kind = DesktopAcrylicKind.Thin;
                    Verify.AreEqual(DesktopAcrylicKind.Thin, backdrop.Kind, "Updated connected Kind should be Thin");
                });
            }
            finally
            {
                if (window != null)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        window.Close();
                    });
                }
            }
        }
#endif
    }
}
