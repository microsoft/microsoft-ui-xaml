// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using System;
using System.Collections.Generic;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class NavigationView41BPaneMetricsTests : ApiTestBase
    {
        [TestMethod]
        public void GenericSetValueClampsNegativePaneMetricsWithoutChangingOtherProperties()
        {
            var seeded = new[] { 512.25, 36.5, 902.75, 240.25 };
            var scenario = new PaneMetricScenario(seeded);
            RunOnUIThread.Execute(scenario.Run);
            var defaults = new[] { 641.0, 48.0, 1008.0, 320.0 };
            Verify.AreEqual(defaults.Length, scenario.Traces.Count, "All four metrics must be exercised.");
            for (int i = 0; i < defaults.Length; i++)
            {
                var trace = scenario.Traces[i];
                var positive = 21.25 + i;
                var expected = new[] { positive, 0.0, positive + 0.5, 0.0, positive, 0.0 };
                Verify.AreEqual(expected.Length, trace.Samples.Count, trace.Name + ": every transition must be observed.");
                for (int step = 0; step < expected.Length; step++)
                {
                    var sample = trace.Samples[step];
                    Verify.AreEqual(expected[step], sample.EffectiveValue,
                        trace.Name + ": the effective dependency-property value must clamp only negatives.");
                    Verify.AreEqual(expected[step], sample.TypedValues[i],
                        trace.Name + ": the typed read must agree immediately after the generic write.");
                    for (int j = 0; j < defaults.Length; j++)
                    {
                        if (j != i)
                        {
                            Verify.AreEqual(seeded[j], sample.TypedValues[j],
                                "Updating " + trace.Name + " must not change " + scenario.Traces[j].Name + ".");
                        }
                    }
                }
                Verify.AreEqual(defaults[i], trace.Cleared.EffectiveValue);
                Verify.AreEqual(defaults[i], trace.Cleared.TypedValues[i],
                    "Clearing " + trace.Name + " must restore its default, not the last coerced value.");
                for (int j = 0; j < seeded.Length; j++)
                {
                    if (j != i)
                    {
                        Verify.AreEqual(seeded[j], trace.Cleared.TypedValues[j],
                            "Clearing " + trace.Name + " must preserve the local value of " + scenario.Traces[j].Name + ".");
                    }
                }
            }
        }

        private sealed class PaneMetricScenario
        {
            public readonly List<PaneMetricTrace> Traces = new List<PaneMetricTrace>();
            private readonly double[] _seeded;

            public PaneMetricScenario(double[] seeded)
            {
                _seeded = seeded;
            }

            public void Run()
            {
                var nav = new NavigationView();
                var metrics = new (DependencyProperty Property, Func<double> GetTyped, string Name)[]
                {
                    (NavigationView.CompactModeThresholdWidthProperty, () => nav.CompactModeThresholdWidth, nameof(nav.CompactModeThresholdWidth)),
                    (NavigationView.CompactPaneLengthProperty, () => nav.CompactPaneLength, nameof(nav.CompactPaneLength)),
                    (NavigationView.ExpandedModeThresholdWidthProperty, () => nav.ExpandedModeThresholdWidth, nameof(nav.ExpandedModeThresholdWidth)),
                    (NavigationView.OpenPaneLengthProperty, () => nav.OpenPaneLength, nameof(nav.OpenPaneLength))
                };
                for (int i = 0; i < metrics.Length; i++)
                {
                    for (int j = 0; j < metrics.Length; j++)
                    {
                        nav.SetValue(metrics[j].Property, _seeded[j]);
                    }
                    var metric = metrics[i];
                    var samples = new List<PaneMetricSample>();
                    var positive = 21.25 + i;
                    foreach (var input in new[] { positive, -1.25 - i, positive + 0.5, 0.0, positive, -0.5 })
                    {
                        nav.SetValue(metric.Property, input);
                        var typed = new double[metrics.Length];
                        for (int j = 0; j < typed.Length; j++)
                        {
                            typed[j] = metrics[j].GetTyped();
                        }
                        samples.Add(new PaneMetricSample((double)nav.GetValue(metric.Property), typed));
                    }
                    nav.ClearValue(metric.Property);
                    var clearedTyped = new double[metrics.Length];
                    for (int j = 0; j < clearedTyped.Length; j++)
                    {
                        clearedTyped[j] = metrics[j].GetTyped();
                    }
                    var cleared = new PaneMetricSample((double)nav.GetValue(metric.Property), clearedTyped);
                    Traces.Add(new PaneMetricTrace(metric.Name, samples.AsReadOnly(), cleared));
                }
            }
        }

        private sealed class PaneMetricSample
        {
            public PaneMetricSample(double effectiveValue, double[] typedValues)
            {
                EffectiveValue = effectiveValue;
                TypedValues = Array.AsReadOnly(typedValues);
            }

            public double EffectiveValue { get; }
            public IReadOnlyList<double> TypedValues { get; }
        }

        private sealed class PaneMetricTrace
        {
            public PaneMetricTrace(string name, IReadOnlyList<PaneMetricSample> samples, PaneMetricSample cleared)
            {
                Name = name;
                Samples = samples;
                Cleared = cleared;
            }

            public string Name { get; }
            public IReadOnlyList<PaneMetricSample> Samples { get; }
            public PaneMetricSample Cleared { get; }
        }
    }
}
