// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Contract: CornerRadiusToThicknessConverter (Microsoft.UI.Xaml.Controls.Primitives) is an IValueConverter whose
    // ConversionKind names which corner radii feed which Thickness edges ("Filter<Edges>From<Corners>"); every edge
    // that is not named is 0, and each copied radius is scaled by Multiplier (IDL default 1.0). ConvertBack is not
    // supported (E_NOTIMPL). The corner values used below are powers of two so that every edge reveals exactly which
    // corner it was copied from.
    [TestClass]
    public class CornerRadiusToThicknessConverterTests : ApiTestBase
    {
        private const double TopLeft = 1;
        private const double TopRight = 2;
        private const double BottomRight = 4;
        private const double BottomLeft = 8;

        private static readonly CornerRadius s_radius = new CornerRadius(TopLeft, TopRight, BottomRight, BottomLeft);

        // Expected Thickness (Left, Top, Right, Bottom) for s_radius and Multiplier 1, derived from the kind names.
        private static readonly Dictionary<CornerRadiusToThicknessConverterKind, Thickness> s_expectedForKind =
            new Dictionary<CornerRadiusToThicknessConverterKind, Thickness>
        {
            { CornerRadiusToThicknessConverterKind.FilterTopAndBottomFromLeft, new Thickness(0, TopLeft, 0, BottomLeft) },
            { CornerRadiusToThicknessConverterKind.FilterTopAndBottomFromRight, new Thickness(0, TopRight, 0, BottomRight) },
            { CornerRadiusToThicknessConverterKind.FilterLeftAndRightFromTop, new Thickness(TopLeft, 0, TopRight, 0) },
            { CornerRadiusToThicknessConverterKind.FilterLeftAndRightFromBottom, new Thickness(BottomLeft, 0, BottomRight, 0) },
            { CornerRadiusToThicknessConverterKind.FilterTopFromTopLeft, new Thickness(0, TopLeft, 0, 0) },
            { CornerRadiusToThicknessConverterKind.FilterTopFromTopRight, new Thickness(0, TopRight, 0, 0) },
            { CornerRadiusToThicknessConverterKind.FilterRightFromTopRight, new Thickness(0, 0, TopRight, 0) },
            { CornerRadiusToThicknessConverterKind.FilterRightFromBottomRight, new Thickness(0, 0, BottomRight, 0) },
            { CornerRadiusToThicknessConverterKind.FilterBottomFromBottomRight, new Thickness(0, 0, 0, BottomRight) },
            { CornerRadiusToThicknessConverterKind.FilterBottomFromBottomLeft, new Thickness(0, 0, 0, BottomLeft) },
            { CornerRadiusToThicknessConverterKind.FilterLeftFromBottomLeft, new Thickness(BottomLeft, 0, 0, 0) },
            { CornerRadiusToThicknessConverterKind.FilterLeftFromTopLeft, new Thickness(TopLeft, 0, 0, 0) },
        };

        // Scenario: one converter instance, every ConversionKind in turn, Multiplier left at its default.
        // Expected: each kind copies exactly the corners its name describes into the edges its name describes.
        [TestMethod]
        public void VerifyConvertMapsEveryConversionKind()
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(Enum.GetValues(typeof(CornerRadiusToThicknessConverterKind)).Length, s_expectedForKind.Count,
                    "The expectation table must cover every CornerRadiusToThicknessConverterKind value.");

                var converter = new CornerRadiusToThicknessConverter();
                foreach (var pair in s_expectedForKind)
                {
                    converter.ConversionKind = pair.Key;
                    var result = converter.Convert(s_radius, typeof(Thickness), null, string.Empty);
                    Verify.IsTrue(result is Thickness, pair.Key + ": Convert must return a boxed Thickness.");
                    VerifyThickness(pair.Value, (Thickness)result, pair.Key.ToString());
                }
            });
        }

        // Scenario: scaling factors 2, 0.5, 0 and -1 (the TabView inset converters in CornerRadius_themeresources.xaml
        // use Multiplier="-1") for every kind.
        // Expected: every copied edge equals corner * Multiplier and the other edges stay exactly 0.
        [TestMethod]
        public void VerifyConvertAppliesMultiplier()
        {
            RunOnUIThread.Execute(() =>
            {
                var converter = new CornerRadiusToThicknessConverter();
                foreach (double multiplier in new[] { 2.0, 0.5, 0.0, -1.0 })
                {
                    converter.Multiplier = multiplier;
                    foreach (var pair in s_expectedForKind)
                    {
                        converter.ConversionKind = pair.Key;
                        var result = (Thickness)converter.Convert(s_radius, typeof(Thickness), null, string.Empty);
                        var unscaled = pair.Value;
                        var expected = new Thickness(
                            unscaled.Left * multiplier,
                            unscaled.Top * multiplier,
                            unscaled.Right * multiplier,
                            unscaled.Bottom * multiplier);
                        VerifyThickness(expected, result, pair.Key + " x " + multiplier);
                    }
                }
            });
        }

        // Scenario: a new converter, its typed properties, the DependencyProperty route and ClearValue.
        // Expected: IDL defaults (FilterLeftAndRightFromTop, 1.0) are reported by the typed getters, by GetValue and by
        // the property metadata; typed sets and SetValue round-trip through both routes; ClearValue restores the defaults;
        // Convert always uses the converter's current properties.
        [TestMethod]
        public void VerifyConverterPropertyDefaultsAndRoundTrip()
        {
            RunOnUIThread.Execute(() =>
            {
                var converter = new CornerRadiusToThicknessConverter();
                var kindProperty = CornerRadiusToThicknessConverter.ConversionKindProperty;
                var multiplierProperty = CornerRadiusToThicknessConverter.MultiplierProperty;
                Verify.IsNotNull(kindProperty, "ConversionKindProperty");
                Verify.IsNotNull(multiplierProperty, "MultiplierProperty");
                Verify.AreNotEqual(kindProperty, multiplierProperty, "The two dependency properties must be distinct.");

                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterLeftAndRightFromTop, converter.ConversionKind, "Default ConversionKind");
                Verify.AreEqual(1.0, converter.Multiplier, "Default Multiplier");
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterLeftAndRightFromTop, converter.GetValue(kindProperty), "Default ConversionKind via GetValue");
                Verify.AreEqual(1.0, converter.GetValue(multiplierProperty), "Default Multiplier via GetValue");
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterLeftAndRightFromTop,
                    kindProperty.GetMetadata(typeof(CornerRadiusToThicknessConverter)).DefaultValue, "ConversionKind metadata default");
                Verify.AreEqual(1.0, multiplierProperty.GetMetadata(typeof(CornerRadiusToThicknessConverter)).DefaultValue, "Multiplier metadata default");

                // Default converter maps TopLeft/TopRight to Left/Right.
                VerifyThickness(new Thickness(TopLeft, 0, TopRight, 0),
                    (Thickness)converter.Convert(s_radius, typeof(Thickness), null, string.Empty), "default converter");

                converter.ConversionKind = CornerRadiusToThicknessConverterKind.FilterBottomFromBottomLeft;
                converter.Multiplier = 3;
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterBottomFromBottomLeft, converter.GetValue(kindProperty), "Typed ConversionKind set is stored in its DP");
                Verify.AreEqual(3.0, converter.GetValue(multiplierProperty), "Typed Multiplier set is stored in its DP");
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterBottomFromBottomLeft, converter.ConversionKind, "Typed ConversionKind read back");
                Verify.AreEqual(3.0, converter.Multiplier, "Typed Multiplier read back");
                VerifyThickness(new Thickness(0, 0, 0, BottomLeft * 3),
                    (Thickness)converter.Convert(s_radius, typeof(Thickness), null, string.Empty), "after typed set");

                converter.SetValue(kindProperty, CornerRadiusToThicknessConverterKind.FilterRightFromTopRight);
                converter.SetValue(multiplierProperty, 0.25);
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterRightFromTopRight, converter.ConversionKind, "SetValue ConversionKind is visible through the typed getter");
                Verify.AreEqual(0.25, converter.Multiplier, "SetValue Multiplier is visible through the typed getter");
                VerifyThickness(new Thickness(0, 0, TopRight * 0.25, 0),
                    (Thickness)converter.Convert(s_radius, typeof(Thickness), null, string.Empty), "after SetValue");

                converter.ClearValue(kindProperty);
                converter.ClearValue(multiplierProperty);
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterLeftAndRightFromTop, converter.ConversionKind, "ClearValue restores the default ConversionKind");
                Verify.AreEqual(1.0, converter.Multiplier, "ClearValue restores the default Multiplier");
                VerifyThickness(new Thickness(TopLeft, 0, TopRight, 0),
                    (Thickness)converter.Convert(s_radius, typeof(Thickness), null, string.Empty), "after ClearValue");
            });
        }

        // Scenario: ConvertBack, and Convert with a value that is not a CornerRadius.
        // Expected: ConvertBack reports E_NOTIMPL (NotImplementedException) for any input and leaves the converter unchanged;
        // Convert rejects a non-CornerRadius value with E_NOINTERFACE (InvalidCastException) instead of producing a Thickness.
        [TestMethod]
        public void VerifyConvertBackAndInvalidInputAreRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                var converter = new CornerRadiusToThicknessConverter
                {
                    ConversionKind = CornerRadiusToThicknessConverterKind.FilterTopFromTopLeft,
                    Multiplier = 2
                };

                Verify.Throws<NotImplementedException>(
                    () => converter.ConvertBack(new Thickness(1, 2, 3, 4), typeof(CornerRadius), null, string.Empty),
                    "ConvertBack of a Thickness must report E_NOTIMPL.");
                Verify.Throws<NotImplementedException>(
                    () => converter.ConvertBack(s_radius, typeof(CornerRadius), "parameter", "en-US"),
                    "ConvertBack must report E_NOTIMPL regardless of value, parameter and language.");
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterTopFromTopLeft, converter.ConversionKind, "ConvertBack must not change ConversionKind");
                Verify.AreEqual(2.0, converter.Multiplier, "ConvertBack must not change Multiplier");

                Verify.Throws<InvalidCastException>(
                    () => converter.Convert("not a corner radius", typeof(Thickness), null, string.Empty),
                    "Convert of a non-CornerRadius value must fail instead of producing a Thickness.");

                // The converter remains usable after the rejected calls.
                VerifyThickness(new Thickness(0, TopLeft * 2, 0, 0),
                    (Thickness)converter.Convert(s_radius, typeof(Thickness), null, string.Empty), "after rejected calls");
            });
        }

        // Scenario: converters declared in markup (as CornerRadius_themeresources.xaml does) and used by bindings from
        // a Border's CornerRadius to its BorderThickness and Margin.
        // Expected: the binding engine passes the CornerRadius through the converter, honoring the markup-set
        // ConversionKind and Multiplier (including the negative inset multiplier). The negative inset is bound to Margin because
        // Padding and BorderThickness reject negative values (CDependencyObject::ValidateThicknessValue), while FrameworkElement.Margin
        // has no such validation; the -1 multiplier mirrors the TabView inset converters in CornerRadius_themeresources.xaml.
        [TestMethod]
        public void VerifyConverterAppliesThroughXamlBinding()
        {
            Border border = null;
            RunOnUIThread.Execute(() =>
            {
                border = (Border)XamlReader.Load(
                    @"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                              xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                              x:Name='RootBorder' Width='100' Height='100' CornerRadius='1,2,4,8'>
                        <Border.Resources>
                            <primitives:CornerRadiusToThicknessConverter x:Key='TopRightDoubled' ConversionKind='FilterTopFromTopRight' Multiplier='2' />
                            <primitives:CornerRadiusToThicknessConverter x:Key='BottomLeftInset' ConversionKind='FilterLeftFromBottomLeft' Multiplier='-1' />
                        </Border.Resources>
                        <Border.BorderThickness>
                            <Binding ElementName='RootBorder' Path='CornerRadius' Converter='{StaticResource TopRightDoubled}' />
                        </Border.BorderThickness>
                        <Border.Margin>
                            <Binding ElementName='RootBorder' Path='CornerRadius' Converter='{StaticResource BottomLeftInset}' />
                        </Border.Margin>
                    </Border>");
                Content = border;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var topRightDoubled = (CornerRadiusToThicknessConverter)border.Resources["TopRightDoubled"];
                Verify.AreEqual(CornerRadiusToThicknessConverterKind.FilterTopFromTopRight, topRightDoubled.ConversionKind, "Markup ConversionKind");
                Verify.AreEqual(2.0, topRightDoubled.Multiplier, "Markup Multiplier");

                VerifyThickness(new Thickness(0, TopRight * 2, 0, 0), border.BorderThickness, "BorderThickness binding");
                VerifyThickness(new Thickness(-BottomLeft, 0, 0, 0), border.Margin, "Margin binding (negative inset)");

                // Changing the source re-runs the converter.
                border.CornerRadius = new CornerRadius(0, 5, 0, 3);
                border.UpdateLayout();
                VerifyThickness(new Thickness(0, 10, 0, 0), border.BorderThickness, "BorderThickness after CornerRadius change");
                VerifyThickness(new Thickness(-3, 0, 0, 0), border.Margin, "Margin after CornerRadius change");

                Content = null;
            });
        }

        private static void VerifyThickness(Thickness expected, Thickness actual, string context)
        {
            Verify.AreEqual(expected.Left, actual.Left, context + ": Left");
            Verify.AreEqual(expected.Top, actual.Top, context + ": Top");
            Verify.AreEqual(expected.Right, actual.Right, context + ": Right");
            Verify.AreEqual(expected.Bottom, actual.Bottom, context + ": Bottom");
        }
    }
}
