// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using Common;
using Microsoft.UI.Composition;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Private.Media;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.Win32;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using Windows.UI;
using Windows.UI.ViewManagement;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // API tests for AcrylicBrush, MicaBackdrop and the material policy (MaterialHelper) that they share.
    // AcrylicBrush state is observed through the internal AcrylicTestApi (the composition brush the AcrylicBrush
    // hands to XAML), like AcrylicBrushPage does. MaterialHelper is per UI thread, so every MaterialHelperTestApi,
    // AcrylicTestApi and AcrylicBrush call runs inside RunOnUIThread.
    [TestClass]
    public class MaterialsCoverageTests : ApiTestBase
    {
        private const int WaitTimeoutInMS = 10000;

        private static readonly Color OpaqueTint = Color.FromArgb(255, 32, 64, 128);
        private static readonly Color InitialFallback = Color.FromArgb(255, 200, 100, 50);

        // Scenario: set AcrylicBrush.TintOpacity (through the property and through TintOpacityProperty) to in-range values,
        //           the exact bounds 0 and 1, values just outside the range, infinities and NaN.
        // Expected: values in [0, 1] are kept; values outside are clamped to the nearest bound and written back, so the
        //           property, GetValue and the last property-changed notification all report the clamped value; NaN,
        //           which has no order, is stored unchanged.
        // A failure means: TintOpacity accepts out-of-range opacities or clamps values that are already valid.
        [TestMethod]
        public void TintOpacityIsClampedToZeroOneRange()
        {
            RunOnUIThread.Execute(() =>
            {
                var brush = new AcrylicBrush();
                var observed = new List<double>();
                long token = brush.RegisterPropertyChangedCallback(AcrylicBrush.TintOpacityProperty, (s, dp) => observed.Add(((AcrylicBrush)s).TintOpacity));
                try
                {
                    Verify.AreEqual(1.0, brush.TintOpacity, "Default TintOpacity");

                    var cases = new (double input, double expected, string what)[]
                    {
                        (0.4, 0.4, "a value inside the range"),
                        (1.5, 1.0, "a value above 1"),
                        (0.0, 0.0, "exactly 0"),
                        (-0.25, 0.0, "a value below 0"),
                        (1.0, 1.0, "exactly 1"),
                        (Math.BitIncrement(1.0), 1.0, "the smallest double above 1"),
                        (0.25, 0.25, "another value inside the range"),
                        (-double.Epsilon, 0.0, "the largest double below 0"),
                        (double.PositiveInfinity, 1.0, "+Infinity"),
                        (0.5, 0.5, "0.5"),
                        (double.NegativeInfinity, 0.0, "-Infinity"),
                    };

                    bool useIdentifier = false;
                    foreach (var (input, expected, what) in cases)
                    {
                        int notificationsBefore = observed.Count;
                        if (useIdentifier)
                        {
                            brush.SetValue(AcrylicBrush.TintOpacityProperty, input);
                        }
                        else
                        {
                            brush.TintOpacity = input;
                        }
                        string how = useIdentifier ? "SetValue(TintOpacityProperty)" : "TintOpacity setter";
                        useIdentifier = !useIdentifier;

                        string message = string.Format(CultureInfo.InvariantCulture, "TintOpacity after setting {0} ({1}) through {2}", what, input, how);
                        Verify.AreEqual(expected, brush.TintOpacity, message);
                        Verify.AreEqual(expected, (double)brush.GetValue(AcrylicBrush.TintOpacityProperty), message + " (GetValue)");
                        Verify.IsTrue(observed.Count > notificationsBefore, message + ": a property-changed notification is raised");
                        Verify.AreEqual(expected, observed[observed.Count - 1], message + ": the last notification reports the stored value");
                    }

                    brush.TintOpacity = double.NaN;
                    Verify.IsTrue(double.IsNaN(brush.TintOpacity), "NaN is stored unchanged");
                    brush.TintOpacity = 0.75;
                    Verify.AreEqual(0.75, brush.TintOpacity, "A valid value replaces NaN");
                }
                finally
                {
                    brush.UnregisterPropertyChangedCallback(AcrylicBrush.TintOpacityProperty, token);
                }
            });
        }

        // Scenario: set the nullable AcrylicBrush.TintLuminosityOpacity to in-range values, the exact bounds, values just
        //           outside the range, infinity, NaN and null, then ClearValue.
        // Expected: the default is null; values in [0, 1] are kept; values outside are clamped and written back; NaN is
        //           kept; null and ClearValue leave no value.
        // A failure means: TintLuminosityOpacity stores out-of-range values, clamps valid ones or loses the null state.
        [TestMethod]
        public void TintLuminosityOpacityIsClampedToZeroOneRangeAndNullIsKept()
        {
            RunOnUIThread.Execute(() =>
            {
                var brush = new AcrylicBrush();
                Verify.IsFalse(brush.TintLuminosityOpacity.HasValue, "Default TintLuminosityOpacity is null");
                Verify.IsNull(brush.GetValue(AcrylicBrush.TintLuminosityOpacityProperty), "Default GetValue(TintLuminosityOpacityProperty) is null");

                var cases = new (double input, double expected, string what)[]
                {
                    (0.65, 0.65, "a value inside the range"),
                    (1.5, 1.0, "a value above 1"),
                    (0.0, 0.0, "exactly 0"),
                    (-1.0, 0.0, "a value below 0"),
                    (1.0, 1.0, "exactly 1"),
                    (Math.BitIncrement(1.0), 1.0, "the smallest double above 1"),
                    (0.3, 0.3, "another value inside the range"),
                    (-double.Epsilon, 0.0, "the largest double below 0"),
                    (double.PositiveInfinity, 1.0, "+Infinity"),
                };

                foreach (var (input, expected, what) in cases)
                {
                    brush.TintLuminosityOpacity = input;
                    string message = string.Format(CultureInfo.InvariantCulture, "TintLuminosityOpacity after setting {0} ({1})", what, input);
                    Verify.IsTrue(brush.TintLuminosityOpacity.HasValue, message + " has a value");
                    Verify.AreEqual(expected, brush.TintLuminosityOpacity.Value, message);
                    Verify.AreEqual(expected, (double)brush.GetValue(AcrylicBrush.TintLuminosityOpacityProperty), message + " (GetValue)");
                }

                brush.TintLuminosityOpacity = double.NaN;
                Verify.IsTrue(brush.TintLuminosityOpacity.HasValue && double.IsNaN(brush.TintLuminosityOpacity.Value), "NaN is stored unchanged");

                brush.TintLuminosityOpacity = null;
                Verify.IsFalse(brush.TintLuminosityOpacity.HasValue, "Setting null clears the luminosity opacity");

                brush.SetValue(AcrylicBrush.TintLuminosityOpacityProperty, 2.0);
                Verify.AreEqual(1.0, brush.TintLuminosityOpacity.Value, "A value set through the identifier is clamped too");

                brush.ClearValue(AcrylicBrush.TintLuminosityOpacityProperty);
                Verify.IsFalse(brush.TintLuminosityOpacity.HasValue, "ClearValue restores the null default");
            });
        }

        // Scenario: with the acrylic material allowed, connect an AcrylicBrush with an opaque TintColor and no
        //           TintLuminosityOpacity (semi-transparent effective tint), then make the effective tint opaque or not:
        //           TintLuminosityOpacity=0.5 (alpha 255*1.0), TintColor alpha 254, alpha 255 again, TintOpacity 0.99
        //           (alpha 252) and exactly 1.0.
        // Expected: an effective tint alpha of exactly 255 rebuilds the brush as an opaque tint effect without a backdrop
        //           (no LuminosityColor/OpaqueFallbackColor properties); any lower alpha rebuilds it as the blurred
        //           backdrop effect. With TintLuminosityOpacity set, the tint alpha is TintColor.A * TintOpacity rounded.
        // A failure means: the brush keeps sampling (and blurring) the backdrop under an opaque tint, or drops the
        //                  backdrop for a translucent tint.
        [TestMethod]
        public void OpaqueEffectiveTintRebuildsConnectedAcrylicBrushWithoutBackdrop()
        {
            // Acrylic also needs transparency effects on and Energy Saver off (MaterialHelper::UpdatePolicyStatus).
            using var acrylicEnvironment = EnsureAcrylicEnvironment();
            AcrylicBrush brush = null;
            MaterialSetupHelper materialSetup = null;
            RunOnUIThread.Execute(() =>
            {
                materialSetup = new MaterialSetupHelper(ignoreAreEffectsFast: true, simulateDisabledByPolicy: false);
                brush = new AcrylicBrush { TintColor = OpaqueTint, TintOpacity = 1.0, FallbackColor = InitialFallback };
            });

            try
            {
                var api = ConnectAcrylicBrush(brush);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "Precondition: the acrylic material is in use (not the fallback color)");
                    var translucent = VerifyAcrylicEffect(api, expectOpaque: false, expectedTint: null, what: "Without TintLuminosityOpacity");
                    Verify.IsTrue(translucent.TintColor.A < 255, "Without TintLuminosityOpacity the opaque TintColor is made translucent (tint opacity modifier)");
                    Verify.AreEqual(OpaqueTint.R, translucent.TintColor.R, "Tint red");
                    Verify.AreEqual(OpaqueTint.G, translucent.TintColor.G, "Tint green");
                    Verify.AreEqual(OpaqueTint.B, translucent.TintColor.B, "Tint blue");
                    var previous = api.CompositionBrush;

                    brush.TintLuminosityOpacity = 0.5;
                    VerifyAcrylicEffect(api, expectOpaque: true, expectedTint: OpaqueTint, what: "TintLuminosityOpacity=0.5 with an opaque TintColor");
                    Verify.IsFalse(ReferenceEquals(previous, api.CompositionBrush), "The brush is rebuilt when the tint becomes opaque");
                    previous = api.CompositionBrush;

                    var almostOpaqueTint = Color.FromArgb(254, OpaqueTint.R, OpaqueTint.G, OpaqueTint.B);
                    brush.TintColor = almostOpaqueTint;
                    VerifyAcrylicEffect(api, expectOpaque: false, expectedTint: almostOpaqueTint, what: "TintColor alpha 254");
                    Verify.IsFalse(ReferenceEquals(previous, api.CompositionBrush), "The brush is rebuilt when the tint stops being opaque");

                    brush.TintColor = OpaqueTint;
                    VerifyAcrylicEffect(api, expectOpaque: true, expectedTint: OpaqueTint, what: "TintColor alpha 255 again");

                    brush.TintOpacity = 0.99;
                    VerifyAcrylicEffect(api, expectOpaque: false, expectedTint: Color.FromArgb(252, OpaqueTint.R, OpaqueTint.G, OpaqueTint.B), what: "TintOpacity 0.99 (alpha round(255*0.99)=252)");

                    brush.TintOpacity = 1.0;
                    VerifyAcrylicEffect(api, expectOpaque: true, expectedTint: OpaqueTint, what: "TintOpacity exactly 1");
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "Tint changes keep the acrylic material in use");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => materialSetup.Dispose());
            }
        }

#if MUX_PRERELEASE
        // Scenario: connect an acrylic brush, toggle noise off and on, and rebuild the effect with noise disabled.
        // Expected: the noise opacity changes in place, and a rebuilt effect retains the disabled state.
        [TestMethod]
        public void IsNoiseEnabledUpdatesConnectedAcrylicBrush()
        {
            using var acrylicEnvironment = EnsureAcrylicEnvironment();
            AcrylicBrush brush = null;
            MaterialSetupHelper materialSetup = null;
            RunOnUIThread.Execute(() =>
            {
                materialSetup = new MaterialSetupHelper(ignoreAreEffectsFast: true, simulateDisabledByPolicy: false);
                brush = new AcrylicBrush { TintColor = OpaqueTint, TintOpacity = 0.6, FallbackColor = InitialFallback };
            });

            try
            {
                var api = ConnectAcrylicBrush(brush);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "Precondition: the acrylic material is in use");
                    var effectBrush = VerifyAcrylicEffect(api, expectOpaque: false, expectedTint: null, what: "Translucent acrylic").Brush;
                    VerifyNoiseOpacity(effectBrush, 0.02f);

                    CallProduct("Disable noise", () => brush.IsNoiseEnabled = false);
                    Verify.IsTrue(ReferenceEquals(effectBrush, api.CompositionBrush), "Disabling noise keeps the existing brush");
                    VerifyNoiseOpacity(effectBrush, 0.0f);

                    CallProduct("Enable noise", () => brush.IsNoiseEnabled = true);
                    Verify.IsTrue(ReferenceEquals(effectBrush, api.CompositionBrush), "Enabling noise keeps the existing brush");
                    VerifyNoiseOpacity(effectBrush, 0.02f);

                    CallProduct("Disable noise before rebuilding", () => brush.IsNoiseEnabled = false);
                    brush.TintOpacity = 1.0;
                    brush.TintLuminosityOpacity = 1.0;
                    var opaqueBrush = VerifyAcrylicEffect(api, expectOpaque: true, expectedTint: OpaqueTint, what: "Opaque acrylic").Brush;
                    Verify.IsFalse(ReferenceEquals(effectBrush, opaqueBrush), "The opaque tint rebuilds the effect");
                    VerifyNoiseOpacity(opaqueBrush, 0.0f);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => materialSetup.Dispose());
            }
        }

        private static void VerifyNoiseOpacity(CompositionEffectBrush brush, float expected)
        {
            Verify.AreEqual(CompositionGetValueStatus.Succeeded, brush.Properties.TryGetScalar("NoiseOpacity.Opacity", out float actual), "NoiseOpacity.Opacity exists");
            Verify.AreEqual(expected, actual, "NoiseOpacity.Opacity");
        }
#endif

        // Scenario: connect a translucent acrylic brush (not cross-fading), change FallbackColor to a semi-transparent color,
        //           then make the tint opaque and change FallbackColor again.
        // Expected: the change is applied to the existing brush: the opaque copy of the fallback color under the backdrop
        //           (OpaqueFallbackColor.Color, alpha forced to 255) is updated and no cross-fade property appears. The
        //           opaque-tint brush has no backdrop, so a FallbackColor change leaves it untouched.
        // A failure means: a FallbackColor change rebuilds or animates a steady acrylic brush, blends the backdrop on a
        //                  non-opaque fallback, or writes fallback properties into an opaque brush.
        [TestMethod]
        public void FallbackColorChangeUpdatesSteadyAcrylicBrushInPlace()
        {
            // Acrylic also needs transparency effects on and Energy Saver off (MaterialHelper::UpdatePolicyStatus).
            using var acrylicEnvironment = EnsureAcrylicEnvironment();
            AcrylicBrush brush = null;
            MaterialSetupHelper materialSetup = null;
            RunOnUIThread.Execute(() =>
            {
                materialSetup = new MaterialSetupHelper(ignoreAreEffectsFast: true, simulateDisabledByPolicy: false);
                brush = new AcrylicBrush { TintColor = OpaqueTint, TintOpacity = 0.6, FallbackColor = InitialFallback };
            });

            try
            {
                var api = ConnectAcrylicBrush(brush);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "Precondition: the acrylic material is in use (not the fallback color)");
                    var effectBrush = VerifyAcrylicEffect(api, expectOpaque: false, expectedTint: null, what: "Translucent acrylic").Brush;
                    VerifyColorProperty(effectBrush, "OpaqueFallbackColor.Color", InitialFallback, "Initial opaque fallback color");
                    VerifyNoColorProperty(effectBrush, "FallbackColor.Color", "A steady acrylic brush has no cross-fade fallback color");

                    SetFallbackColor(brush, Color.FromArgb(128, 10, 20, 30));
                    Verify.IsTrue(ReferenceEquals(effectBrush, api.CompositionBrush), "FallbackColor changes are applied to the existing brush");
                    VerifyColorProperty(effectBrush, "OpaqueFallbackColor.Color", Color.FromArgb(255, 10, 20, 30), "The backdrop is blended on the new fallback color made opaque");
                    VerifyNoColorProperty(effectBrush, "FallbackColor.Color", "No cross-fade is started for a steady acrylic brush");
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "The acrylic material stays in use");

                    brush.TintOpacity = 1.0;
                    brush.TintLuminosityOpacity = 1.0;
                    var opaqueBrush = VerifyAcrylicEffect(api, expectOpaque: true, expectedTint: OpaqueTint, what: "Opaque tint (TintOpacity 1, TintLuminosityOpacity 1)").Brush;

                    SetFallbackColor(brush, Color.FromArgb(255, 1, 2, 3));
                    Verify.IsTrue(ReferenceEquals(opaqueBrush, api.CompositionBrush), "FallbackColor changes keep the opaque-tint brush");
                    VerifyNoColorProperty(opaqueBrush, "OpaqueFallbackColor.Color", "An opaque-tint brush has no backdrop fallback color to update");
                    VerifyNoColorProperty(opaqueBrush, "FallbackColor.Color", "No cross-fade is started for an opaque-tint brush");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => materialSetup.Dispose());
            }
        }

        // Scenario: through MaterialHelperTestApi, turn on IgnoreAreEffectsFast, connect an acrylic brush, then turn
        //           SimulateDisabledByPolicy on (twice) and off, and toggle IgnoreAreEffectsFast; read both hooks after
        //           every change and restore them.
        // Expected: each getter returns the last value set. Simulated policy-disabled switches the connected brush to
        //           its fallback at once (cross-fading, then a plain color brush of FallbackColor); setting the same value
        //           again changes nothing; turning it off returns to the acrylic effect.
        // A failure means: the test hooks do not round-trip, or the material policy does not drive AcrylicBrush fallback.
        [TestMethod]
        public void PolicyTestHooksRoundTripAndSwitchAcrylicBrushToFallback()
        {
            // Acrylic also needs transparency effects on and Energy Saver off (MaterialHelper::UpdatePolicyStatus).
            using var acrylicEnvironment = EnsureAcrylicEnvironment();
            AcrylicBrush brush = null;
            MaterialSetupHelper materialSetup = null;
            bool originalIgnore = false;
            bool originalSimulate = false;
            var fallback = Color.FromArgb(255, 16, 128, 32);
            RunOnUIThread.Execute(() =>
            {
                originalIgnore = MaterialHelperTestApi.IgnoreAreEffectsFast;
                originalSimulate = MaterialHelperTestApi.SimulateDisabledByPolicy;
                materialSetup = new MaterialSetupHelper(ignoreAreEffectsFast: true, simulateDisabledByPolicy: false);
                Verify.IsTrue(MaterialHelperTestApi.IgnoreAreEffectsFast, "IgnoreAreEffectsFast reads back true");
                Verify.IsFalse(MaterialHelperTestApi.SimulateDisabledByPolicy, "SimulateDisabledByPolicy reads back false");
                brush = new AcrylicBrush { TintColor = OpaqueTint, TintOpacity = 0.6, FallbackColor = fallback };
            });

            try
            {
                var api = ConnectAcrylicBrush(brush);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "Precondition: the acrylic material is in use (not the fallback color)");

                    MaterialHelperTestApi.SimulateDisabledByPolicy = true;
                    Verify.IsTrue(MaterialHelperTestApi.SimulateDisabledByPolicy, "SimulateDisabledByPolicy reads back true");
                    Verify.IsFalse(api.IsUsingAcrylicBrush, "Simulated policy-disabled switches the brush to its fallback immediately");
                    var crossFade = api.CompositionBrush as CompositionEffectBrush;
                    Verify.IsNotNull(crossFade, "The switch to fallback cross-fades with an effect brush");
                    VerifyColorProperty(crossFade, "FallbackColor.Color", fallback, "The cross-fade fades to FallbackColor");
                });

                Verify.IsTrue(WaitForFrameCondition(() => IsColorBrush(api.CompositionBrush, fallback)),
                    "After the cross-fade the brush should be a plain color brush of FallbackColor");

                RunOnUIThread.Execute(() =>
                {
                    var settled = api.CompositionBrush;
                    MaterialHelperTestApi.SimulateDisabledByPolicy = true;
                    Verify.IsTrue(MaterialHelperTestApi.SimulateDisabledByPolicy, "SimulateDisabledByPolicy still reads true after setting the same value");
                    Verify.IsTrue(ReferenceEquals(settled, api.CompositionBrush), "Setting the same policy value again does not touch the brush");
                    Verify.IsFalse(api.IsUsingAcrylicBrush, "The brush stays in fallback");

                    MaterialHelperTestApi.SimulateDisabledByPolicy = false;
                    Verify.IsFalse(MaterialHelperTestApi.SimulateDisabledByPolicy, "SimulateDisabledByPolicy reads back false");
                    Verify.IsTrue(api.IsUsingAcrylicBrush, "Clearing the simulated policy switches back to acrylic immediately");
                });

                Verify.IsTrue(WaitForFrameCondition(() =>
                    {
                        var effect = api.CompositionBrush as CompositionEffectBrush;
                        return effect != null && effect.Properties.TryGetColor("FallbackColor.Color", out _) == CompositionGetValueStatus.NotFound;
                    }),
                    "After the cross-fade back the brush should be the steady acrylic effect");

                RunOnUIThread.Execute(() =>
                {
                    MaterialHelperTestApi.IgnoreAreEffectsFast = false;
                    Verify.IsFalse(MaterialHelperTestApi.IgnoreAreEffectsFast, "IgnoreAreEffectsFast reads back false");
                    MaterialHelperTestApi.IgnoreAreEffectsFast = true;
                    Verify.IsTrue(MaterialHelperTestApi.IgnoreAreEffectsFast, "IgnoreAreEffectsFast reads back true again");

                    var setup = materialSetup;
                    materialSetup = null;
                    setup.Dispose();
                    Verify.IsFalse(MaterialHelperTestApi.IgnoreAreEffectsFast, "MaterialSetupHelper.Dispose clears IgnoreAreEffectsFast");
                    Verify.IsFalse(MaterialHelperTestApi.SimulateDisabledByPolicy, "MaterialSetupHelper.Dispose clears SimulateDisabledByPolicy");
                });
            }
            finally
            {
                // Restore the hooks unconditionally and without assertions so a failure above cannot leak test state.
                RunOnUIThread.Execute(() =>
                {
                    materialSetup?.Dispose();
                    MaterialHelperTestApi.IgnoreAreEffectsFast = originalIgnore;
                    MaterialHelperTestApi.SimulateDisabledByPolicy = originalSimulate;
                });
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(originalIgnore, MaterialHelperTestApi.IgnoreAreEffectsFast, "IgnoreAreEffectsFast restored");
                Verify.AreEqual(originalSimulate, MaterialHelperTestApi.SimulateDisabledByPolicy, "SimulateDisabledByPolicy restored");
            });
        }

        // Scenario: change MicaBackdrop.Kind through the property, KindProperty and ClearValue while the backdrop is not
        //           used, while it is the test window's SystemBackdrop, and after it was removed from the window again.
        // Expected: the default is Base; every change is stored and raises exactly one property-changed notification;
        //           changing Kind while the backdrop is applied to a window works. (Setting the current value again is not
        //           tested: it raises a notification, see product concern PC-1: generated MUXC enum DP setters box through
        //           ValueHelper::BoxValueIfNecessary -> winrt::box_value and the XAML property system apparently treats a new box
        //           of a non-XAML enum as a different value; observed for Kind, probably all generated MUXC enum properties.)
        //           (The kind passed to the internal MicaController is not observable through public API.)
        // A failure means: MicaBackdrop.Kind does not store or notify changes, or changing it on an applied backdrop fails.
        [TestMethod]
        public void MicaBackdropKindCanChangeWhileDisconnectedAndConnected()
        {
            MicaBackdrop mica = null;
            SystemBackdrop originalBackdrop = null;
            Window window = null;
            var kinds = new List<MicaKind>();
            long token = 0;

            RunOnUIThread.Execute(() =>
            {
                mica = new MicaBackdrop();
                Verify.AreEqual(MicaKind.Base, mica.Kind, "Default Kind");
                Verify.AreEqual(MicaKind.Base, (MicaKind)mica.GetValue(MicaBackdrop.KindProperty), "Default GetValue(KindProperty)");
                token = mica.RegisterPropertyChangedCallback(MicaBackdrop.KindProperty, (s, dp) => kinds.Add(((MicaBackdrop)s).Kind));

                mica.Kind = MicaKind.BaseAlt;
                Verify.AreEqual(MicaKind.BaseAlt, mica.Kind, "Kind set to BaseAlt");
                Verify.AreEqual(MicaKind.BaseAlt, (MicaKind)mica.GetValue(MicaBackdrop.KindProperty), "GetValue after setting BaseAlt");
                Verify.AreEqual(1, kinds.Count, "One notification for the change to BaseAlt");
                mica.SetValue(MicaBackdrop.KindProperty, MicaKind.Base);
                Verify.AreEqual(MicaKind.Base, mica.Kind, "Kind set to Base through KindProperty");
                mica.Kind = MicaKind.BaseAlt;

                Log.Comment("MicaController.IsSupported() = " + MicaController.IsSupported());
                window = MUXControlsTestApp.App.CurrentWindow;
                originalBackdrop = window.SystemBackdrop;
            });

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    window.SystemBackdrop = mica;
                    Verify.IsTrue(ReferenceEquals(mica, window.SystemBackdrop), "The MicaBackdrop is the window's SystemBackdrop");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    mica.Kind = MicaKind.Base;
                    Verify.AreEqual(MicaKind.Base, mica.Kind, "Kind changed to Base while applied to the window");
                    mica.Kind = MicaKind.BaseAlt;
                    Verify.AreEqual(MicaKind.BaseAlt, mica.Kind, "Kind changed to BaseAlt while applied to the window");
                    mica.ClearValue(MicaBackdrop.KindProperty);
                    Verify.AreEqual(MicaKind.Base, mica.Kind, "ClearValue restores the Base default while applied to the window");
                    Verify.IsTrue(ReferenceEquals(mica, window.SystemBackdrop), "The MicaBackdrop is still the window's SystemBackdrop");
                });
                IdleSynchronizer.Wait();
            }
            finally
            {
                RunOnUIThread.Execute(() => window.SystemBackdrop = originalBackdrop);
                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(originalBackdrop, window.SystemBackdrop), "The window's original SystemBackdrop is restored");
                mica.Kind = MicaKind.BaseAlt;
                Verify.AreEqual(MicaKind.BaseAlt, mica.Kind, "Kind changed after the backdrop was removed from the window");
                mica.UnregisterPropertyChangedCallback(MicaBackdrop.KindProperty, token);

                var expected = new[] { MicaKind.BaseAlt, MicaKind.Base, MicaKind.BaseAlt, MicaKind.Base, MicaKind.BaseAlt, MicaKind.Base, MicaKind.BaseAlt };
                Verify.AreEqual(string.Join(",", expected), string.Join(",", kinds), "One Kind notification per actual change");
            });
        }

        // Scenario (Windows 11 only; Mica is not available on Windows 10, where the test logs and returns): host a MicaBackdrop
        //           in a SystemBackdropElement in the active test window and read the displayed screen pixel at its center:
        //           first for the empty host, then for a backdrop created with Kind=BaseAlt, then for a new one with the default
        //           Kind (Base), then change Kind of that connected backdrop to BaseAlt and back to Base.
        // Expected: the backdrop paints the host, and the two kinds render differently (both checked first, as
        //           preconditions); changing Kind on the connected backdrop repaints it like a backdrop created with that Kind.
        // A failure means: Kind changes are not applied to a MicaBackdrop that is already in use.
        [TestMethod]
        public void MicaBackdropKindChangeRepaintsConnectedBackdrop()
        {
            // UniversalApiContract 14 is Windows 11, the first version with Mica.
            if (!PlatformConfiguration.IsOsVersionGreaterThanOrEqual(OSVersion.TwentyOneH1))
            {
                Log.Warning("Mica requires Windows 11; the rendered Kind-change check does not apply to this OS.");
                return;
            }

            SystemBackdropElement host = null;
            MicaBackdrop mica = null;
            (int X, int Y) center = default;

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("MicaController.IsSupported() = " + MicaController.IsSupported());
                Verify.IsTrue(MicaController.IsSupported(), "Environment precondition: Mica is supported on this Windows 11 machine");
                // Mica draws its inactive fallback color while the window is not active; keep the test window active.
                MUXControlsTestApp.App.CurrentWindow.Activate();
                host = new SystemBackdropElement
                {
                    Width = 200,
                    Height = 200,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                };
                Content = host;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() => center = GetScreenPixelAtCenter(host));
                Color emptyPixel = ReadSettledScreenPixel(center, "the empty SystemBackdropElement");

                RunOnUIThread.Execute(() =>
                    CallProduct("Connecting a BaseAlt MicaBackdrop", () => host.SystemBackdrop = new MicaBackdrop { Kind = MicaKind.BaseAlt }));
                Color baseAltPixel = ReadSettledScreenPixel(center, "a new BaseAlt backdrop", emptyPixel);
                Verify.IsFalse(ColorsMatch(baseAltPixel, emptyPixel), string.Format(CultureInfo.InvariantCulture,
                    "Precondition: the BaseAlt Mica ({0}) paints over the empty host ({1})", baseAltPixel, emptyPixel));

                RunOnUIThread.Execute(() =>
                {
                    mica = new MicaBackdrop();
                    Verify.AreEqual(MicaKind.Base, mica.Kind, "Default Kind");
                    CallProduct("Connecting a Base MicaBackdrop", () => host.SystemBackdrop = mica);
                });
                Color basePixel = ReadSettledScreenPixel(center, "a new Base backdrop", baseAltPixel);
                Verify.IsFalse(ColorsMatch(basePixel, emptyPixel), string.Format(CultureInfo.InvariantCulture,
                    "Precondition: the Base Mica ({0}) paints over the empty host ({1})", basePixel, emptyPixel));
                Verify.IsFalse(ColorsMatch(basePixel, baseAltPixel), string.Format(CultureInfo.InvariantCulture,
                    "Precondition: Base ({0}) and BaseAlt ({1}) Mica render differently on this machine", basePixel, baseAltPixel));

                VerifyKindChangeRepaints(mica, MicaKind.BaseAlt, center, baseAltPixel);
                VerifyKindChangeRepaints(mica, MicaKind.Base, center, basePixel);
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    CallProduct("Disconnecting the MicaBackdrop", () => host.SystemBackdrop = null);
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario (needs the per-user "Transparency effects" setting to be changeable on the test machine): save the
        //           setting and turn transparency effects on, connect an acrylic brush, then turn transparency off and on again
        //           the way the Settings app does (EnableTransparency plus a WM_SETTINGCHANGE broadcast); finally restore the
        //           saved setting.
        // Expected: UISettings reports each change; the connected AcrylicBrush follows the material policy to its
        //           FallbackColor when transparency is off and returns to acrylic when it is on again.
        // A failure means: AcrylicBrush ignores the user's transparency setting (a failed Precondition message means the
        //                  setting could not be changed on this machine).
        [TestMethod]
        public void TurningOffTransparencyEffectsSwitchesAcrylicBrushToFallback()
        {
            VerifyEnergySaverIsOff();
            var uiSettings = new UISettings();
            var settingChanged = new AutoResetEvent(false);
            TypedEventHandler<UISettings, object> onChanged = (s, a) => settingChanged.Set();
            uiSettings.AdvancedEffectsEnabledChanged += onChanged;

            AcrylicBrush brush = null;
            MaterialSetupHelper materialSetup = null;
            var fallback = Color.FromArgb(255, 70, 20, 90);
            try
            {
                // The scope saves the original setting and restores it on Dispose, also when an assertion fails.
                using (var transparency = TransparencyEffectsScope.Capture())
                {
                    transparency.Set(enabled: true);
                    Verify.IsTrue(WaitForFrameCondition(() => new UISettings().AdvancedEffectsEnabled), "Precondition: UISettings.AdvancedEffectsEnabled should report true after transparency is turned on");

                    RunOnUIThread.Execute(() =>
                    {
                        materialSetup = new MaterialSetupHelper(ignoreAreEffectsFast: true, simulateDisabledByPolicy: false);
                        brush = new AcrylicBrush { TintColor = OpaqueTint, TintOpacity = 0.6, FallbackColor = fallback };
                    });
                    var api = ConnectAcrylicBrush(brush);
                    Verify.IsTrue(WaitForFrameCondition(() => api.IsUsingAcrylicBrush), "Precondition: the acrylic material is in use with transparency effects on");

                    settingChanged.Reset();
                    transparency.Set(enabled: false);
                    Verify.IsTrue(settingChanged.WaitOne(WaitTimeoutInMS), "Precondition: UISettings.AdvancedEffectsEnabledChanged should be raised when transparency is turned off");
                    Verify.IsTrue(WaitForFrameCondition(() => !new UISettings().AdvancedEffectsEnabled), "Precondition: UISettings.AdvancedEffectsEnabled should report false after transparency is turned off");
                    Verify.IsTrue(WaitForFrameCondition(() => !api.IsUsingAcrylicBrush), "The brush should switch to fallback when transparency effects are off");
                    Verify.IsTrue(WaitForFrameCondition(() => IsColorBrush(api.CompositionBrush, fallback)), "The brush should settle on a color brush of FallbackColor");

                    settingChanged.Reset();
                    transparency.Set(enabled: true);
                    Verify.IsTrue(settingChanged.WaitOne(WaitTimeoutInMS), "UISettings.AdvancedEffectsEnabledChanged should be raised when transparency is turned on again");
                    Verify.IsTrue(WaitForFrameCondition(() => new UISettings().AdvancedEffectsEnabled), "Transparency effects are on again");
                    Verify.IsTrue(WaitForFrameCondition(() => api.IsUsingAcrylicBrush), "The brush should return to acrylic when transparency effects are on again");
                }
            }
            finally
            {
                uiSettings.AdvancedEffectsEnabledChanged -= onChanged;
                RunOnUIThread.Execute(() => materialSetup?.Dispose());
            }
        }

        // Scenario (needs the system "Animation effects" setting to be changeable): with system animations off, connect an
        //           acrylic brush, then in one UI turn simulate policy-disabled and change FallbackColor while the brush
        //           cross-fades.
        // Expected: the running cross-fade brush is updated in place: its opaque backdrop color (OpaqueFallbackColor.Color)
        //           follows the new fallback immediately. Once the cross-fade completes, the brush is a color brush of the new
        //           FallbackColor (the completed brush is rebuilt from the current FallbackColor, so only the immediate check
        //           is specific to updating the running cross-fade).
        //           A later FallbackColor change on the settled fallback brush animates that same color brush to the new
        //           color; the animated value is only visible in the rendered output, so the test samples the screen pixel at
        //           the center of the painted rectangle every frame until it shows the new (opaque) color. With animations
        //           off that change is not visibly animated: the frames go from the old color to the new one without a
        //           color ramp in between.
        // A failure means: a FallbackColor change during the acrylic-to-fallback transition is lost when animations are off,
        //                  a settled fallback brush does not follow FallbackColor changes, or it animates them although
        //                  animations are off.
        [TestMethod]
        public void FallbackColorChangedDuringCrossFadeIsUsedWhenSystemAnimationsAreOff()
        {
            // Acrylic also needs transparency effects on and Energy Saver off (MaterialHelper::UpdatePolicyStatus).
            using var acrylicEnvironment = EnsureAcrylicEnvironment();
            AcrylicBrush brush = null;
            MaterialSetupHelper materialSetup = null;
            var newFallback = Color.FromArgb(200, 5, 150, 250);
            using (SystemAnimationsScope.TurnOff())
            {
                RunOnUIThread.Execute(() =>
                {
                    materialSetup = new MaterialSetupHelper(ignoreAreEffectsFast: true, simulateDisabledByPolicy: false);
                    brush = new AcrylicBrush { TintColor = OpaqueTint, TintOpacity = 0.6, FallbackColor = InitialFallback };
                });

                try
                {
                    var api = ConnectAcrylicBrush(brush);
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(api.IsUsingAcrylicBrush, "Precondition: the acrylic material is in use");

                        MaterialHelperTestApi.SimulateDisabledByPolicy = true;
                        var crossFade = api.CompositionBrush as CompositionEffectBrush;
                        Verify.IsNotNull(crossFade, "The switch to fallback cross-fades with an effect brush");
                        SetFallbackColor(brush, newFallback);
                        Verify.IsTrue(ReferenceEquals(crossFade, api.CompositionBrush), "The running cross-fade brush is updated in place");
                        VerifyColorProperty(crossFade, "OpaqueFallbackColor.Color", Color.FromArgb(255, newFallback.R, newFallback.G, newFallback.B), "The cross-fade's backdrop color follows the new fallback");
                    });

                    Verify.IsTrue(WaitForFrameCondition(() => IsColorBrush(api.CompositionBrush, newFallback)),
                        "The brush should settle on a color brush of the FallbackColor set during the cross-fade");

                    var repaintColor = Color.FromArgb(255, 220, 40, 40);
                    // An animated repaint (the regression this test catches) would take TintTransitionDuration. Making it long
                    // means the repaint's elapsed time shows an unwanted animation even if the UI thread stalls and the
                    // sampler below misses frames, since the composition animation cannot finish early.
                    var animatedRepaintDuration = TimeSpan.FromSeconds(5);
                    CompositionBrush settled = null;
                    (int X, int Y) center = default;
                    Color before = default;
                    RunOnUIThread.Execute(() =>
                    {
                        brush.TintTransitionDuration = animatedRepaintDuration;
                        settled = api.CompositionBrush;
                        center = GetScreenPixelAtCenter((FrameworkElement)Content);
                        before = ReadScreenPixel(center);
                        Log.Comment(string.Format(CultureInfo.InvariantCulture, "Screen pixel ({0},{1}) before the repaint: {2}", center.X, center.Y, before));
                        Verify.AreEqual((byte)255, before.A, "Precondition: the screen pixel at the rectangle's center can be read");
                        Verify.IsFalse(ColorsMatch(before, repaintColor), "Precondition: the rectangle is not already painted with the new color");
                    });

                    // The repaint is started inside the sampler's first frame callback, so every frame rendered after the
                    // change is sampled: starting it in an earlier UI dispatch would leave a gap in which an (unwanted)
                    // animation could finish unobserved. Verify is not called in the frame callback; its results are
                    // checked once the sampling ends.
                    bool repaintStarted = false;
                    bool settledBrushKept = false;
                    Exception repaintException = null;
                    Color lastPixel = default;
                    var transitionPixels = new List<Color>();
                    int unreadableFrames = 0;
                    var repaintClock = new global::System.Diagnostics.Stopwatch();
                    TimeSpan repaintElapsed = TimeSpan.Zero;
                    bool repainted = WaitForFrameCondition(() =>
                        {
                            if (!repaintStarted)
                            {
                                repaintStarted = true;
                                try
                                {
                                    repaintClock.Start();
                                    brush.FallbackColor = repaintColor;
                                }
                                catch (Exception e)
                                {
                                    repaintException = e;
                                    return true;
                                }
                                settledBrushKept = ReferenceEquals(settled, api.CompositionBrush);
                                return false;
                            }
                            lastPixel = ReadScreenPixel(center);
                            if (!ReferenceEquals(settled, api.CompositionBrush))
                            {
                                return false;
                            }
                            if (lastPixel.A != 255)
                            {
                                unreadableFrames++;
                                return false;
                            }
                            if (ColorsMatch(lastPixel, repaintColor))
                            {
                                repaintElapsed = repaintClock.Elapsed;
                                return true;
                            }
                            if (!ColorsMatch(lastPixel, before))
                            {
                                transitionPixels.Add(lastPixel);
                            }
                            return false;
                        });
                    Verify.IsTrue(repaintStarted, "The sampler should have started the repaint in its first frame callback");
                    Verify.IsNull(repaintException, repaintException == null ? "Setting FallbackColor did not throw" : string.Format(CultureInfo.InvariantCulture,
                        "Setting FallbackColor to {0} threw {1} (0x{2:X8}): {3}", repaintColor, repaintException.GetType().Name, repaintException.HResult, repaintException.Message));
                    Verify.IsTrue(settledBrushKept, "The settled fallback brush is animated in place, not rebuilt");
                    Verify.IsTrue(repainted, string.Format(CultureInfo.InvariantCulture,
                        "The settled fallback brush should paint the new FallbackColor (last screen pixel {0}, unreadable frames {1})", lastPixel, unreadableFrames));
                    Verify.AreEqual(0, unreadableFrames, "The screen pixel could be read in every frame of the repaint");
                    // With animations off the change uses the shortest allowed duration instead of TintTransitionDuration
                    // (AcrylicBrush::MakeColorAnimation), so the new color shows long before an animated repaint could end.
                    Log.Comment(string.Format(CultureInfo.InvariantCulture, "The new color showed {0:F0} ms after the repaint started", repaintElapsed.TotalMilliseconds));
                    Verify.IsLessThan(repaintElapsed.TotalMilliseconds, animatedRepaintDuration.TotalMilliseconds / 2, string.Format(CultureInfo.InvariantCulture,
                        "With animations off the FallbackColor change should not take the {0:F0} ms TintTransitionDuration", animatedRepaintDuration.TotalMilliseconds));
                    // With animations off the color change is not animated (AcrylicBrush::MakeColorAnimation uses the shortest
                    // allowed duration), so the rendered frames jump from the old color to the new one. One or two frames in
                    // between are tolerated for frame timing; an animated transition shows a color ramp over many frames.
                    Verify.IsTrue(transitionPixels.Count <= 2, string.Format(CultureInfo.InvariantCulture,
                        "With animations off the FallbackColor change should not be animated: {0} frames showed a color between {1} and {2} ({3})",
                        transitionPixels.Count, before, repaintColor, string.Join(", ", transitionPixels.GetRange(0, Math.Min(5, transitionPixels.Count)))));
                    RunOnUIThread.Execute(() => Log.Comment("CompositionColorBrush.Color after the repaint: " + ((CompositionColorBrush)settled).Color));
                }
                finally
                {
                    RunOnUIThread.Execute(() => materialSetup.Dispose());
                }
            }
        }

        // ------------------------------------------------------------------------------------------------
        // Helpers
        // ------------------------------------------------------------------------------------------------

        // AcrylicBrush uses the acrylic material only when MaterialHelper::UpdatePolicyStatus finds Energy Saver off,
        // transparency effects on and effects fast; MaterialSetupHelper only overrides the effects-fast part. This turns
        // transparency effects on for the test when they are off (restored when the returned scope is disposed) and fails
        // with an environment precondition message when Energy Saver is on, instead of relying on IsUsingAcrylicBrush.
        private static IDisposable EnsureAcrylicEnvironment()
        {
            VerifyEnergySaverIsOff();
            if (new UISettings().AdvancedEffectsEnabled)
            {
                return null;
            }

            Log.Comment("Transparency effects are off on this machine; turning them on for this test.");
            var transparency = TransparencyEffectsScope.Capture();
            try
            {
                transparency.Set(enabled: true);
                Verify.IsTrue(WaitForFrameCondition(() => new UISettings().AdvancedEffectsEnabled), "Environment precondition: transparency effects should be on");
            }
            catch
            {
                transparency.Dispose();
                throw;
            }
            return transparency;
        }

        private static void VerifyEnergySaverIsOff()
        {
            var energySaver = global::Windows.System.Power.PowerManager.EnergySaverStatus;
            Log.Comment("PowerManager.EnergySaverStatus = " + energySaver);
            Verify.AreNotEqual(global::Windows.System.Power.EnergySaverStatus.On, energySaver, "Environment precondition: Energy Saver must be off for AcrylicBrush to use the acrylic material");
        }

        private AcrylicTestApi ConnectAcrylicBrush(AcrylicBrush brush)
        {
            AcrylicTestApi api = null;
            RunOnUIThread.Execute(() =>
            {
                api = new AcrylicTestApi { AcrylicBrush = brush };
                Verify.IsNull(api.CompositionBrush, "Precondition: the brush has no composition brush before it is used");
                Content = new Rectangle { Width = 120, Height = 80, Fill = brush };
                Content.UpdateLayout();
            });
            Verify.IsTrue(WaitForFrameCondition(() => api.CompositionBrush != null), "The AcrylicBrush should be connected and create its composition brush");
            IdleSynchronizer.Wait();
            return api;
        }

        private struct AcrylicEffectState
        {
            public CompositionEffectBrush Brush;
            public Color TintColor;
        }

        // Checks the shape of the acrylic effect brush: an opaque tint has no backdrop, a translucent tint blends a
        // backdrop with luminosity on an opaque fallback color. Both carry the noise texture and the tint color.
        private static AcrylicEffectState VerifyAcrylicEffect(AcrylicTestApi api, bool expectOpaque, Color? expectedTint, string what)
        {
            var effectBrush = api.CompositionBrush as CompositionEffectBrush;
            Verify.IsNotNull(effectBrush, what + ": acrylic is drawn with a CompositionEffectBrush");
            Verify.AreEqual(CompositionGetValueStatus.Succeeded, effectBrush.Properties.TryGetColor("TintColor.Color", out Color tint), what + ": TintColor.Color");
            if (expectedTint.HasValue)
            {
                Verify.AreEqual(expectedTint.Value, tint, what + ": effective tint color");
            }

            Verify.IsNotNull(effectBrush.GetSourceParameter("Noise"), what + ": the noise texture is set");
            string luminosityStatus = ReadColorProperty(effectBrush, "LuminosityColor.Color", out _);
            string opaqueFallbackStatus = ReadColorProperty(effectBrush, "OpaqueFallbackColor.Color", out _);
            string backdropStatus = ReadSourceParameter(effectBrush, "Backdrop", out CompositionBrush backdrop);
            Log.Comment($"{what}: LuminosityColor.Color={luminosityStatus}, OpaqueFallbackColor.Color={opaqueFallbackStatus}, Backdrop source={backdropStatus}");
            if (expectOpaque)
            {
                Verify.AreEqual(255, (int)tint.A, what + ": the opaque effect uses an opaque tint");
                Verify.IsTrue(IsAbsent(luminosityStatus), what + ": an opaque tint has no luminosity blend (" + luminosityStatus + ")");
                Verify.IsTrue(IsAbsent(opaqueFallbackStatus), what + ": an opaque tint has no backdrop fallback color (" + opaqueFallbackStatus + ")");
                Verify.IsTrue(backdropStatus != "Set", what + ": an opaque tint does not sample the backdrop (" + backdropStatus + ")");
            }
            else
            {
                Verify.IsTrue(tint.A < 255, what + ": the translucent effect uses a translucent tint");
                Verify.AreEqual("Succeeded", luminosityStatus, what + ": a translucent tint has a luminosity blend");
                Verify.AreEqual("Succeeded", opaqueFallbackStatus, what + ": a translucent tint blends the backdrop on the fallback color");
                Verify.IsTrue(backdrop is CompositionBackdropBrush, what + ": a translucent tint samples the backdrop (" + backdropStatus + ")");
            }

            return new AcrylicEffectState { Brush = effectBrush, TintColor = tint };
        }

        private static void VerifyColorProperty(CompositionEffectBrush brush, string name, Color expected, string what)
        {
            Verify.AreEqual(CompositionGetValueStatus.Succeeded, brush.Properties.TryGetColor(name, out Color actual), what + ": " + name + " exists");
            Verify.AreEqual(expected, actual, what);
        }

        private static void VerifyNoColorProperty(CompositionEffectBrush brush, string name, string what)
        {
            string status = ReadColorProperty(brush, name, out _);
            Verify.IsTrue(IsAbsent(status), what + ": " + name + " is not present (" + status + ")");
        }

        // Reads a color property of an effect brush without letting an exception escape the UI-thread callback (that would
        // terminate the test host). A name that the brush's effect graph does not declare may be reported either as
        // NotFound or by an ArgumentException (E_INVALIDARG); both mean the property is not part of the brush ("Throws").
        private static string ReadColorProperty(CompositionEffectBrush brush, string name, out Color value)
        {
            value = default;
            try
            {
                return brush.Properties.TryGetColor(name, out value).ToString();
            }
            catch (ArgumentException e)
            {
                Log.Comment(string.Format(CultureInfo.InvariantCulture, "TryGetColor({0}) threw {1} (0x{2:X8})", name, e.GetType().Name, e.HResult));
                return "Throws";
            }
        }

        private static bool IsAbsent(string status)
        {
            return status == CompositionGetValueStatus.NotFound.ToString() || status == "Throws";
        }

        // Returns "Set", "Null" (declared but unset) or "Throws" (ArgumentException: not a source parameter of the effect graph).
        private static string ReadSourceParameter(CompositionEffectBrush brush, string name, out CompositionBrush source)
        {
            source = null;
            try
            {
                source = brush.GetSourceParameter(name);
                return source != null ? "Set" : "Null";
            }
            catch (ArgumentException e)
            {
                Log.Comment(string.Format(CultureInfo.InvariantCulture, "GetSourceParameter({0}) threw {1} (0x{2:X8})", name, e.GetType().Name, e.HResult));
                return "Throws";
            }
        }

        // Sets FallbackColor inside a UI-thread callback; an exception from the setter fails the test with its details
        // instead of escaping the callback (which would terminate the test host).
        private static void SetFallbackColor(AcrylicBrush brush, Color color)
        {
            try
            {
                brush.FallbackColor = color;
            }
            catch (Exception e)
            {
                Verify.Fail(string.Format(CultureInfo.InvariantCulture, "Setting FallbackColor to {0} threw {1} (0x{2:X8}): {3}", color, e.GetType().Name, e.HResult, e.Message));
            }
        }

        // Runs a product call that may throw on the UI thread and reports the exception as a test failure.
        private static void CallProduct(string what, Action call)
        {
            try
            {
                call();
            }
            catch (Exception e)
            {
                Verify.Fail(string.Format(CultureInfo.InvariantCulture, "{0} threw {1} (0x{2:X8}): {3}", what, e.GetType().Name, e.HResult, e.Message));
            }
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct NativePoint
        {
            public int X;
            public int Y;
        }

        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool ClientToScreen(IntPtr hwnd, ref NativePoint point);

        [DllImport("user32.dll")]
        private static extern IntPtr GetDC(IntPtr hwnd);

        [DllImport("user32.dll")]
        private static extern int ReleaseDC(IntPtr hwnd, IntPtr hdc);

        [DllImport("gdi32.dll")]
        private static extern uint GetPixel(IntPtr hdc, int x, int y);

        // Screen coordinates (physical pixels) of the center of 'element' in the test window. Call on the UI thread.
        private static (int X, int Y) GetScreenPixelAtCenter(FrameworkElement element)
        {
            var hwnd = WinRT.Interop.WindowNative.GetWindowHandle(MUXControlsTestApp.App.CurrentWindow);
            var origin = new NativePoint();
            Verify.IsTrue(ClientToScreen(hwnd, ref origin), "ClientToScreen");
            var bounds = element.TransformToVisual(null).TransformBounds(new Rect(0, 0, element.ActualWidth, element.ActualHeight));
            double scale = element.XamlRoot.RasterizationScale;
            return (origin.X + (int)Math.Round((bounds.X + bounds.Width / 2) * scale), origin.Y + (int)Math.Round((bounds.Y + bounds.Height / 2) * scale));
        }

        // Reads the composed screen pixel (what is actually displayed). Returns a transparent color (which never matches an
        // expected opaque color) when the pixel cannot be read, so it can be called from a rendering callback.
        private static Color ReadScreenPixel((int X, int Y) point)
        {
            IntPtr hdc = GetDC(IntPtr.Zero);
            try
            {
                uint colorRef = GetPixel(hdc, point.X, point.Y);
                if (colorRef == 0xFFFFFFFFu)
                {
                    return Color.FromArgb(0, 0, 0, 0);
                }
                return Color.FromArgb(255, (byte)(colorRef & 0xFF), (byte)((colorRef >> 8) & 0xFF), (byte)((colorRef >> 16) & 0xFF));
            }
            finally
            {
                ReleaseDC(IntPtr.Zero, hdc);
            }
        }

        // Opaque colors are displayed exactly, allowing for 2 levels of rounding per channel.
        private static bool ColorsMatch(Color actual, Color expected)
        {
            return actual.A == 255 && Math.Abs(actual.R - expected.R) <= 2 && Math.Abs(actual.G - expected.G) <= 2 && Math.Abs(actual.B - expected.B) <= 2;
        }

        // Waits until the displayed screen pixel at 'point' is readable, differs from 'previous' (when given: the state the
        // screen is changing from), and has not changed for SettledFrameCount rendered frames (a newly connected system
        // backdrop fades in), and returns it.
        private static Color ReadSettledScreenPixel((int X, int Y) point, string what, Color? previous = null)
        {
            const int SettledFrameCount = 20;
            Color candidate = default;
            int sameFrames = 0;
            bool leftPrevious = previous == null;
            bool settled = WaitForFrameCondition(() =>
            {
                var pixel = ReadScreenPixel(point);
                if (!leftPrevious)
                {
                    leftPrevious = pixel.A == 255 && !ColorsMatch(pixel, previous.Value);
                    if (!leftPrevious)
                    {
                        return false;
                    }
                }

                if (pixel.A == 255 && candidate.A == 255 && ColorsMatch(pixel, candidate))
                {
                    sameFrames++;
                }
                else
                {
                    candidate = pixel;
                    sameFrames = 0;
                }
                return sameFrames >= SettledFrameCount;
            });
            Verify.IsTrue(settled, string.Format(CultureInfo.InvariantCulture, "The screen pixel ({0},{1}) should settle for {2} (last {3}, changed from the previous state: {4})",
                point.X, point.Y, what, candidate, leftPrevious));
            Log.Comment(string.Format(CultureInfo.InvariantCulture, "Settled screen pixel for {0}: {1}", what, candidate));
            return candidate;
        }

        private static void VerifyKindChangeRepaints(MicaBackdrop mica, MicaKind kind, (int X, int Y) center, Color expectedPixel)
        {
            RunOnUIThread.Execute(() =>
            {
                CallProduct("Changing MicaBackdrop.Kind to " + kind, () => mica.Kind = kind);
                Verify.AreEqual(kind, mica.Kind, "Kind changed on the connected backdrop");
            });
            Color lastPixel = default;
            bool repainted = WaitForFrameCondition(() =>
            {
                lastPixel = ReadScreenPixel(center);
                return ColorsMatch(lastPixel, expectedPixel);
            });
            if (!repainted)
            {
                // Tells a missing repaint apart from an environment change (window deactivated, covered, wallpaper change).
                RunOnUIThread.Execute(() => Log.Comment(string.Format(CultureInfo.InvariantCulture, "After the timeout: screen pixel {0}, test window visible {1}",
                    ReadScreenPixel(center), MUXControlsTestApp.App.CurrentWindow.Visible)));
            }
            Verify.IsTrue(repainted, string.Format(CultureInfo.InvariantCulture,
                "Changing Kind to {0} on the connected backdrop should paint it like a new {0} backdrop ({1}); last screen pixel {2}", kind, expectedPixel, lastPixel));
        }

        private static bool IsColorBrush(CompositionBrush brush, Color color)
        {
            return brush is CompositionColorBrush colorBrush && colorBrush.Color == color;
        }

        // Evaluates 'condition' on the UI thread once per rendered frame until it is true (bounded by WaitTimeoutInMS).
        private static bool WaitForFrameCondition(Func<bool> condition)
        {
            var satisfied = new ManualResetEvent(false);
            EventHandler<object> onRendering = null;
            onRendering = (s, e) =>
            {
                if (condition())
                {
                    Microsoft.UI.Xaml.Media.CompositionTarget.Rendering -= onRendering;
                    satisfied.Set();
                }
            };
            RunOnUIThread.Execute(() => Microsoft.UI.Xaml.Media.CompositionTarget.Rendering += onRendering);
            bool result = satisfied.WaitOne(WaitTimeoutInMS);
            if (!result)
            {
                RunOnUIThread.Execute(() => Microsoft.UI.Xaml.Media.CompositionTarget.Rendering -= onRendering);
            }
            return result;
        }

        // Turns the system "Animation effects" setting (SPI_SETCLIENTAREAANIMATION, read by UISettings.AnimationsEnabled)
        // off for the current session and restores the original value on Dispose.
        private sealed class SystemAnimationsScope : IDisposable
        {
            private const uint SPI_GETCLIENTAREAANIMATION = 0x1042;
            private const uint SPI_SETCLIENTAREAANIMATION = 0x1043;
            private const uint SPIF_SENDCHANGE = 0x2;

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfoGet(uint action, uint param, ref int value, uint winIni);

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfoSet(uint action, uint param, IntPtr value, uint winIni);

            private readonly bool _originalEnabled;

            private SystemAnimationsScope(bool originalEnabled)
            {
                _originalEnabled = originalEnabled;
            }

            public static SystemAnimationsScope TurnOff()
            {
                int enabled = 0;
                Verify.IsTrue(SystemParametersInfoGet(SPI_GETCLIENTAREAANIMATION, 0, ref enabled, 0), "SPI_GETCLIENTAREAANIMATION");
                var scope = new SystemAnimationsScope(enabled != 0);
                try
                {
                    Set(false);
                    Verify.IsFalse(new UISettings().AnimationsEnabled, "Precondition: UISettings.AnimationsEnabled should be false after turning animation effects off");
                }
                catch
                {
                    // The caller never gets the scope, so restore the original setting here before failing.
                    SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(scope._originalEnabled ? 1 : 0), SPIF_SENDCHANGE);
                    throw;
                }
                return scope;
            }

            public void Dispose()
            {
                Set(_originalEnabled);
                Verify.AreEqual(_originalEnabled, new UISettings().AnimationsEnabled, "System animation effects are restored");
            }

            private static void Set(bool enabled)
            {
                Verify.IsTrue(SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(enabled ? 1 : 0), SPIF_SENDCHANGE),
                    "SPI_SETCLIENTAREAANIMATION " + enabled);
            }
        }

        // Changes the per-user "Transparency effects" setting like the Settings app (EnableTransparency plus a
        // WM_SETTINGCHANGE "ImmersiveColorSet" broadcast) and restores the original registry state on Dispose.
        private sealed class TransparencyEffectsScope : IDisposable
        {
            private const string PersonalizeKey = @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize";
            private const string ValueName = "EnableTransparency";
            private static readonly IntPtr HWND_BROADCAST = new IntPtr(0xffff);
            private const uint WM_SETTINGCHANGE = 0x001A;
            private const uint SMTO_ABORTIFHUNG = 0x0002;

            [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "SendMessageTimeoutW", SetLastError = true)]
            private static extern IntPtr SendMessageTimeout(IntPtr hWnd, uint msg, UIntPtr wParam, string lParam, uint flags, uint timeout, out UIntPtr result);

            private readonly object _originalValue;

            private TransparencyEffectsScope(object originalValue)
            {
                _originalValue = originalValue;
            }

            public static TransparencyEffectsScope Capture()
            {
                using (var key = Registry.CurrentUser.OpenSubKey(PersonalizeKey))
                {
                    var original = key?.GetValue(ValueName);
                    // Logged so the setting can be restored by hand if the test process dies inside the scope.
                    Log.Comment(string.Format(CultureInfo.InvariantCulture, @"Original HKCU\{0}\{1} = {2}", PersonalizeKey, ValueName, original ?? "<not set>"));
                    return new TransparencyEffectsScope(original);
                }
            }

            public void Set(bool enabled)
            {
                using (var key = Registry.CurrentUser.CreateSubKey(PersonalizeKey))
                {
                    key.SetValue(ValueName, enabled ? 1 : 0, RegistryValueKind.DWord);
                }
                Broadcast();
            }

            public void Dispose()
            {
                using (var key = Registry.CurrentUser.CreateSubKey(PersonalizeKey))
                {
                    if (_originalValue == null)
                    {
                        key.DeleteValue(ValueName, throwOnMissingValue: false);
                    }
                    else
                    {
                        key.SetValue(ValueName, _originalValue, RegistryValueKind.DWord);
                    }
                }
                Broadcast();
            }

            private static void Broadcast()
            {
                SendMessageTimeout(HWND_BROADCAST, WM_SETTINGCHANGE, UIntPtr.Zero, "ImmersiveColorSet", SMTO_ABORTIFHUNG, 5000, out _);
            }
        }
    }
}
