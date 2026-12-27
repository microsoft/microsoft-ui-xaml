// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Threading;
using Common;
using Microsoft.UI.Composition;
using Microsoft.UI.Private.Media;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Windows.UI;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // API tests for RevealBrush connection and fallback rendering. In WinUI 3 Reveal always renders its fallback
    // (RevealBrush::OnMaterialPolicyStatusChanged forces the policy-disabled path), so a connected Reveal brush paints its
    // FallbackColor with a plain composition color brush. The brush state is observed through the internal
    // RevealBrushTestApi. Every call runs on the UI thread (the material helper behind Reveal is per UI thread).
    [TestClass]
    public class RevealBrushCoverageTests : ApiTestBase
    {
        private const int WaitTimeoutInMS = 10000;

        // Scenario: paint a Border with a RevealBackgroundBrush, check it, remove the Border from the tree, change
        //           FallbackColor while the brush is unused, put the Border back; then the same with a RevealBorderBrush
        //           used as BorderBrush.
        // Expected: an unused brush has no composition brush. While used, the brush is in fallback mode and paints a
        //           CompositionColorBrush of FallbackColor (Color is not used) and targets no Reveal light. Once unused
        //           its composition brush is released, a FallbackColor change does not recreate it, and using the brush
        //           again paints the current FallbackColor.
        // A failure means: Reveal brushes leak composition resources while unused, paint a stale color after reuse, or
        //                  try to use Reveal lighting that WinUI 3 disables.
        [TestMethod]
        public void RevealBrushRendersFallbackColorOnlyWhileConnected()
        {
            VerifyConnectDisconnectReconnect(
                () => new RevealBackgroundBrush { Color = Color.FromArgb(255, 30, 30, 30), FallbackColor = Color.FromArgb(255, 255, 165, 0) },
                (border, brush) => border.Background = brush,
                Color.FromArgb(255, 0, 0, 139),
                "RevealBackgroundBrush");

            VerifyConnectDisconnectReconnect(
                () => new RevealBorderBrush { Color = Color.FromArgb(255, 220, 220, 220), FallbackColor = Color.FromArgb(255, 0, 128, 0), TargetTheme = ApplicationTheme.Dark },
                (border, brush) => { border.BorderBrush = brush; border.BorderThickness = new Thickness(4); },
                Color.FromArgb(255, 128, 0, 128),
                "RevealBorderBrush");
        }

        // Scenario: use a RevealBackgroundBrush and a RevealBorderBrush at the same time; while both are used change the
        //           background brush's FallbackColor (opaque, fully transparent, alpha 1), Color, AlwaysUseFallback and
        //           TargetTheme; then remove the two Borders one after the other.
        // Expected: a FallbackColor change repaints the used brush right away with the new color; a fully transparent
        //           FallbackColor needs no composition brush, while alpha 1 does; Color, AlwaysUseFallback and TargetTheme
        //           keep painting FallbackColor. Removing one Border releases only that brush's composition brush; the
        //           other keeps painting until its Border is removed too.
        // A failure means: FallbackColor changes are not applied to a used Reveal brush, the transparent shortcut is
        //                  wrong, or releasing one Reveal brush affects another one that is still in use.
        [TestMethod]
        public void RevealBrushesShareConnectionAndTrackFallbackColorChanges()
        {
            var backgroundFallback = Color.FromArgb(255, 10, 20, 30);
            var borderFallback = Color.FromArgb(255, 40, 50, 60);
            RevealBackgroundBrush backgroundBrush = null;
            RevealBorderBrush borderBrush = null;
            RevealBrushTestApi backgroundApi = null;
            RevealBrushTestApi borderApi = null;
            Border backgroundHost = null;
            Border borderHost = null;
            StackPanel panel = null;

            RunOnUIThread.Execute(() =>
            {
                backgroundBrush = new RevealBackgroundBrush { FallbackColor = backgroundFallback };
                borderBrush = new RevealBorderBrush { FallbackColor = borderFallback };
                backgroundApi = new RevealBrushTestApi { RevealBrush = backgroundBrush };
                borderApi = new RevealBrushTestApi { RevealBrush = borderBrush };
                backgroundHost = new Border { Width = 100, Height = 40, Background = backgroundBrush };
                borderHost = new Border { Width = 100, Height = 40, BorderThickness = new Thickness(4), BorderBrush = borderBrush };
                panel = new StackPanel();
                panel.Children.Add(backgroundHost);
                panel.Children.Add(borderHost);
                Content = panel;
                Content.UpdateLayout();
            });

            Verify.IsTrue(WaitForFrameCondition(() => backgroundApi.CompositionBrush != null && borderApi.CompositionBrush != null),
                "Both Reveal brushes should be connected");

            RunOnUIThread.Execute(() =>
            {
                VerifyPaintsFallback(backgroundApi, backgroundFallback, "Background brush");
                VerifyPaintsFallback(borderApi, borderFallback, "Border brush");
                var borderComposition = borderApi.CompositionBrush;

                var newFallback = Color.FromArgb(255, 200, 10, 10);
                backgroundBrush.FallbackColor = newFallback;
                VerifyPaintsFallback(backgroundApi, newFallback, "Background brush after a FallbackColor change");

                backgroundBrush.FallbackColor = Color.FromArgb(0, 200, 10, 10);
                Verify.IsNull(backgroundApi.CompositionBrush, "A fully transparent FallbackColor needs no composition brush");
                Verify.IsTrue(backgroundApi.IsInFallbackMode, "The brush stays in fallback mode");

                var barelyVisible = Color.FromArgb(1, 200, 10, 10);
                backgroundBrush.FallbackColor = barelyVisible;
                VerifyPaintsFallback(backgroundApi, barelyVisible, "Background brush with FallbackColor alpha 1");

                backgroundBrush.Color = Color.FromArgb(255, 255, 0, 0);
                VerifyPaintsFallback(backgroundApi, barelyVisible, "Background brush after a Color change");
                backgroundBrush.AlwaysUseFallback = true;
                VerifyPaintsFallback(backgroundApi, barelyVisible, "Background brush with AlwaysUseFallback");
                backgroundBrush.TargetTheme = ApplicationTheme.Dark;
                VerifyPaintsFallback(backgroundApi, barelyVisible, "Background brush after a TargetTheme change");

                Verify.IsTrue(ReferenceEquals(borderComposition, borderApi.CompositionBrush), "Changes to one brush do not touch the other brush");

                panel.Children.Remove(backgroundHost);
            });

            Verify.IsTrue(WaitForFrameCondition(() => backgroundApi.CompositionBrush == null),
                "The background brush should release its composition brush once its Border is removed");

            RunOnUIThread.Execute(() =>
            {
                VerifyPaintsFallback(borderApi, borderFallback, "Border brush while the other brush is released");
                panel.Children.Remove(borderHost);
            });

            Verify.IsTrue(WaitForFrameCondition(() => borderApi.CompositionBrush == null),
                "The border brush should release its composition brush once its Border is removed");
        }

        // ------------------------------------------------------------------------------------------------
        // Helpers
        // ------------------------------------------------------------------------------------------------

        private void VerifyConnectDisconnectReconnect(Func<RevealBrush> createBrush, Action<Border, RevealBrush> applyBrush, Color laterFallback, string what)
        {
            Log.Comment(what);
            RevealBrush brush = null;
            RevealBrushTestApi api = null;
            Border host = null;
            Color initialFallback = default;

            RunOnUIThread.Execute(() =>
            {
                brush = createBrush();
                initialFallback = brush.FallbackColor;
                api = new RevealBrushTestApi { RevealBrush = brush };
                Verify.IsNull(api.CompositionBrush, what + ": an unused brush has no composition brush");
                host = new Border { Width = 100, Height = 60 };
                applyBrush(host, brush);
                Content = host;
                Content.UpdateLayout();
            });

            Verify.IsTrue(WaitForFrameCondition(() => api.CompositionBrush != null), what + ": the brush should be connected when its Border is shown");

            RunOnUIThread.Execute(() =>
            {
                VerifyPaintsFallback(api, initialFallback, what + " while used");
                Verify.IsNull(api.NoiseBrush, what + ": the fallback does not use the noise texture");
                Content = null;
            });

            Verify.IsTrue(WaitForFrameCondition(() => api.CompositionBrush == null), what + ": the composition brush should be released once the Border is removed");

            RunOnUIThread.Execute(() => brush.FallbackColor = laterFallback);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.IsNull(api.CompositionBrush, what + ": a FallbackColor change does not recreate the brush while it is unused"));

            RunOnUIThread.Execute(() =>
            {
                Content = host;
                Content.UpdateLayout();
            });

            Verify.IsTrue(WaitForFrameCondition(() => api.CompositionBrush != null), what + ": the brush should be connected again when its Border is shown again");
            RunOnUIThread.Execute(() =>
            {
                VerifyPaintsFallback(api, laterFallback, what + " when used again");
                Content = null;
            });
            Verify.IsTrue(WaitForFrameCondition(() => api.CompositionBrush == null), what + ": the composition brush should be released again");
        }

        private static void VerifyPaintsFallback(RevealBrushTestApi api, Color fallback, string what)
        {
            Verify.IsTrue(api.IsInFallbackMode, what + ": Reveal renders in fallback mode");
            var colorBrush = api.CompositionBrush as CompositionColorBrush;
            Verify.IsNotNull(colorBrush, what + ": the fallback is painted with a CompositionColorBrush");
            Verify.AreEqual(fallback, colorBrush.Color, what + ": the fallback color");
            Verify.IsFalse(api.IsHoverLightSet, what + ": no hover light targets the brush");
            Verify.IsFalse(api.IsBorderLightSet, what + ": no border light targets the brush");
            Verify.IsFalse(api.IsAmbientLightSet, what + ": no ambient light targets the brush");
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
    }
}
