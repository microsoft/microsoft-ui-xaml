// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Runtime.ExceptionServices;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.AnimatedVisuals;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Color = Windows.UI.Color;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class AnimatedIconVisualSourcePart2CoverageTests : ApiTestBase
    {
        private const string Foreground = "Foreground";
        private static readonly string[] s_ignoredNames = { "NotAThemeProperty", "foreground", "" };
        private static readonly Color s_seed = Color.FromArgb(0xC2, 0x00, 0x59, 0xFF);
        private static readonly Color s_live = Color.FromArgb(0x78, 0xAB, 0x23, 0x6E);
        private static readonly Color s_independent = Color.FromArgb(0xFF, 0x46, 0x91, 0xCE);
        private static readonly Color s_surviving = Color.FromArgb(0xFF, 0x27, 0xCF, 0x84);
        private static readonly Color s_offstage = Color.FromArgb(0xFF, 0x82, 0xE9, 0x34);
        private static readonly Color s_ignored = Color.FromArgb(0xFF, 0xFA, 0x1B, 0x79);
        private static readonly Color s_unsampled = Color.FromArgb(0xFE, 0x01, 0x02, 0x03);

        [TestMethod]
        public void GlobalNavigationButtonForegroundPersistsAcrossVisuals()
        {
            ExerciseForegroundLifecycle(CreateGlobalNavigationButton, Color.FromArgb(0xFF, 0, 0, 0));
        }

        [TestMethod]
        public void SettingsForegroundPersistsAcrossVisuals()
        {
            ExerciseForegroundLifecycle(CreateSettings, Color.FromArgb(0xFF, 0x13, 0x17, 0x18));
        }

        [TestMethod]
        public void ChevronDownSmallForegroundPersistsAcrossVisuals()
        {
            ExerciseForegroundLifecycle(CreateChevronDown, Color.FromArgb(0xFF, 0x06, 0x08, 0x08));
        }

        [TestMethod]
        public void ChevronRightDownSmallForegroundPersistsAcrossVisuals()
        {
            ExerciseForegroundLifecycle(CreateChevronRightDown, Color.FromArgb(0xFF, 0x06, 0x08, 0x08));
        }

        private static IAnimatedVisualSource2 CreateGlobalNavigationButton()
        {
            return new AnimatedGlobalNavigationButtonVisualSource();
        }

        private static IAnimatedVisualSource2 CreateSettings()
        {
            return new AnimatedSettingsVisualSource();
        }

        private static IAnimatedVisualSource2 CreateChevronDown()
        {
            return new AnimatedChevronDownSmallVisualSource();
        }

        private static IAnimatedVisualSource2 CreateChevronRightDown()
        {
            return new AnimatedChevronRightDownSmallVisualSource();
        }

        private void ExerciseForegroundLifecycle(Func<IAnimatedVisualSource2> createSource, Color defaultColor,
            [CallerMemberName] string testMethod = null)
        {
            string context = nameof(AnimatedIconVisualSourcePart2CoverageTests) + "." + testMethod;
            IAnimatedVisualSource2 source = null;
            IAnimatedVisualSource2 independentSource = null;
            StackPanel host = null;
            var live = new List<HostedVisual>();
            Exception bodyFailure = null;

            try
            {
                OnUI(() =>
                {
                    source = createSource();
                    independentSource = createSource();
                    host = new StackPanel { Orientation = Orientation.Horizontal };
                    Content = host;
                }, context + ": create visual sources and host");

                var independent = CreateVisual(context + " [independent]", host, live, independentSource);
                AssertColors(context, "fresh source", new[] { defaultColor }, independent);

                OnUI(() =>
                {
                    source.SetColorProperty(Foreground, s_live);
                    source.SetColorProperty(Foreground, s_seed);
                    WriteIgnoredColors(source);
                }, context + ": set foreground before first creation");
                var first = CreateVisual(context + " [first]", host, live, source);
                AssertColors(context, "first creation after pre-create writes", new[] { s_seed, defaultColor }, first, independent);
                var second = CreateVisual(context + " [second]", host, live, source);
                AssertColors(context, "second creation", new[] { s_seed, s_seed, defaultColor }, first, second, independent);

                OnUI(() => source.SetColorProperty(Foreground, s_live), context + ": translucent live write");
                AssertColors(context, "translucent live write", new[] { s_live, s_live, defaultColor }, first, second, independent);
                OnUI(() => source.SetColorProperty(Foreground, s_live), context + ": repeated source live write");
                AssertColors(context, "repeated source live write", new[] { s_live, s_live, defaultColor }, first, second, independent);

                // An already-created independent visual cannot expose a shared cached foreground.
                IAnimatedVisualSource2 freshSource = null;
                OnUI(() => freshSource = createSource(), context + ": create fresh source after live theming");
                var fresh = CreateVisual(context + " [fresh]", host, live, freshSource);
                AssertColors(context, "fresh source after live theming", new[] { defaultColor, s_live, s_live, defaultColor },
                    fresh, first, second, independent);
                CloseVisual(context + " [fresh]", host, live, fresh);

                OnUI(() => independentSource.SetColorProperty(Foreground, s_independent), context + ": independent source live write");
                AssertColors(context, "independent source live write", new[] { s_live, s_live, s_independent }, first, second, independent);

                foreach (var name in s_ignoredNames)
                {
                    OnUI(() => source.SetColorProperty(name, s_ignored), context + ": write ignored name '" + name + "'");
                    AssertColors(context, "ignored name '" + name + "'", new[] { s_live, s_live, s_independent }, first, second, independent);
                }

                var secondSize = ReadRootSize(second, "before closing first visual");
                var independentSize = ReadRootSize(independent, "before closing first visual");
                CloseVisual(context + " [first]", host, live, first);
                var survivingSecondSize = ReadRootSize(second, "after closing first visual");
                var survivingIndependentSize = ReadRootSize(independent, "after closing first visual");
                Verify.AreEqual(secondSize, survivingSecondSize, second.Context + ": closing the first visual must not resize the surviving sibling root.");
                Verify.AreEqual(independentSize, survivingIndependentSize, independent.Context + ": closing the first visual must not resize the independent root.");
                AssertColors(context, "after closing first visual and before the next write", new[] { s_live, s_independent }, second, independent);
                OnUI(() => source.SetColorProperty(Foreground, s_surviving), context + ": live write after closing first visual");
                AssertColors(context, "live write after closing first visual", new[] { s_surviving, s_independent }, second, independent);

                CloseVisual(context + " [second]", host, live, second);
                var replacement = CreateVisual(context + " [replacement]", host, live, source);
                AssertColors(context, "recreation without a new write", new[] { s_surviving, s_independent }, replacement, independent);

                CloseVisual(context + " [replacement]", host, live, replacement);
                OnUI(() =>
                {
                    source.SetColorProperty(Foreground, s_offstage);
                    WriteIgnoredColors(source);
                }, context + ": write foreground with no live root");
                var recreated = CreateVisual(context + " [recreated]", host, live, source);
                AssertColors(context, "recreation after offstage write", new[] { s_offstage, s_independent }, recreated, independent);
                OnUI(() => source.SetColorProperty(Foreground, s_live), context + ": live write after recreation");
                AssertColors(context, "live write after recreation", new[] { s_live, s_independent }, recreated, independent);
            }
            catch (Exception e)
            {
                bodyFailure = e;
                throw;
            }
            finally
            {
                try
                {
                    OnUI(() =>
                    {
                        var failures = new List<Exception>();
                        for (int i = live.Count - 1; i >= 0; i--)
                        {
                            live[i].DetachAndDispose(host, failures);
                        }
                        TryTeardown(failures, context + ": clear scenario content", () => Content = null);
                        if (failures.Count != 0)
                        {
                            throw new AggregateException(context + ": scenario cleanup failed.", failures);
                        }
                    }, context + ": foreground scenario cleanup", runIfLate: true);
                }
                catch (Exception cleanupFailure) when (bodyFailure != null)
                {
                    throw new AggregateException(context + ": foreground scenario and cleanup both failed.", bodyFailure, cleanupFailure);
                }
            }
        }

        private static void WriteIgnoredColors(IAnimatedVisualSource2 source)
        {
            foreach (var name in s_ignoredNames)
            {
                source.SetColorProperty(name, s_ignored);
            }
        }

        private static HostedVisual CreateVisual(string context, StackPanel host, List<HostedVisual> live, IAnimatedVisualSource2 source)
        {
            var probe = new HostedVisual(context);
            object diagnostics = null;
            bool duplicateVisual = false;
            OnUI(() =>
            {
                var compositor = CompositionTarget.GetCompositorForCurrentThread();
                probe.Visual = source.TryCreateAnimatedVisual(compositor, out diagnostics);
                duplicateVisual = live.Exists(other => other.Visual == probe.Visual);
                if (probe.Visual != null && !duplicateVisual)
                {
                    live.Add(probe);
                    probe.Root = probe.Visual.RootVisual;
                }
            }, context + ": create animated visual");
            RequireProbe(probe.Visual != null, "Creation on the UI compositor must return a visual.");
            RequireProbe(!duplicateVisual, "Each call must return an independent visual.");
            Verify.IsNull(diagnostics, "Successful creation does not return diagnostics.");
            RequireProbe(probe.Root != null, "The created visual must have a root.");
            RequireProbe(!live.Exists(other => other != probe && other.Root == probe.Root), "Live visuals must not share a root.");

            OnUI(() =>
            {
                probe.Host = new Border { Width = 48, Height = 48 };
                host.Children.Add(probe.Host);
                ElementCompositionPreview.SetElementChildVisual(probe.Host, probe.Root);
                host.UpdateLayout();
            }, context + ": attach animated visual");
            return probe;
        }

        private static void RequireProbe(bool condition, string message)
        {
            if (!condition)
            {
                Verify.Fail(message);
                // Verify can report a failure without throwing in the AppX host.
                throw new InvalidOperationException(message);
            }
        }

        private static Vector2 ReadRootSize(HostedVisual probe, string step)
        {
            string operation = probe.Context + ": read root size " + step;
            Vector2 size = default;
            OnUI(() =>
            {
                try
                {
                    size = probe.Root.Size;
                }
                catch (Exception e)
                {
                    throw new InvalidOperationException(operation + " failed.", e);
                }
            }, operation);
            return size;
        }

        private static void CloseVisual(string context, StackPanel host, List<HostedVisual> live, HostedVisual probe)
        {
            bool closed = false;
            OnUI(() =>
            {
                var failures = new List<Exception>();
                probe.DetachAndDispose(host, failures);
                if (failures.Count != 0)
                {
                    throw new AggregateException(context + ": closing animated visual failed.", failures);
                }

                const int RO_E_CLOSED = unchecked((int)0x80000013);
                try
                {
                    var unused = probe.Root.Size;
                }
                catch (Exception e) when (e is ObjectDisposedException || e.HResult == RO_E_CLOSED)
                {
                    closed = true;
                }
            }, context + ": close animated visual");
            live.Remove(probe);
            Verify.IsTrue(closed, "Disposing the animated visual must close its own root immediately.");
        }

        private static bool TryTeardown(List<Exception> failures, string operation, Action action)
        {
            try
            {
                action();
                return true;
            }
            catch (Exception e)
            {
                failures.Add(new InvalidOperationException(operation + " failed.", e));
                return false;
            }
        }

        private static void AssertColors(string context, string step, Color[] expected, params HostedVisual[] probes)
        {
            // Brush.Color is evaluated on the compositor. Latch it into a test-owned property set,
            // without replacing the brush's own animation or writing any product state.
            CompositionPropertySet spy = null;
            var animations = new List<ExpressionAnimation>();
            var brushes = new List<CompositionColorBrush>();
            var spritesByVisual = new List<List<(int? Fill, int? Stroke)>>();
            var samples = new List<Color>();
            var statuses = new List<CompositionGetValueStatus>();
            string sampleContext = context + " [" + step + "]";
            Exception sampleFailure = null;
            try
            {
                OnUI(() =>
                {
                    var compositor = CompositionTarget.GetCompositorForCurrentThread();
                    spy = compositor.CreatePropertySet();
                    foreach (var probe in probes)
                    {
                        var sprites = new List<CompositionSpriteShape>();
                        CollectSpriteShapes(probe.Root, sprites);
                        if (sprites.Count == 0)
                        {
                            throw new InvalidOperationException(probe.Context + ": no sprite shapes to sample.");
                        }
                        var spriteBrushes = new List<(int? Fill, int? Stroke)>();
                        spritesByVisual.Add(spriteBrushes);
                        foreach (var sprite in sprites)
                        {
                            var fill = TrackBrush(sprite.FillBrush);
                            var stroke = TrackBrush(sprite.StrokeBrush);
                            if (!fill.HasValue && !stroke.HasValue)
                            {
                                throw new InvalidOperationException(probe.Context + ": sprite " + (spriteBrushes.Count + 1) + " has no foreground color brush.");
                            }
                            spriteBrushes.Add((fill, stroke));
                        }
                    }

                    int? TrackBrush(CompositionBrush brush)
                    {
                        if (!(brush is CompositionColorBrush colorBrush))
                        {
                            return null;
                        }
                        int index = brushes.IndexOf(colorBrush);
                        if (index >= 0)
                        {
                            return index;
                        }
                        index = brushes.Count;
                        brushes.Add(colorBrush);
                        var key = "Brush" + index;
                        spy.InsertColor(key, s_unsampled);
                        var expression = compositor.CreateExpressionAnimation("brush.Color");
                        animations.Add(expression);
                        expression.SetReferenceParameter("brush", colorBrush);
                        spy.StartAnimation(key, expression);
                        return index;
                    }
                }, sampleContext + ": start foreground sampling");

                WaitForRenderFrames(sampleContext);
                OnUI(() =>
                {
                    for (int i = 0; i < animations.Count; i++)
                    {
                        spy.StopAnimation("Brush" + i);
                    }
                }, sampleContext + ": stop foreground sampling");
                WaitForRenderFrames(sampleContext);

                OnUI(() =>
                {
                    for (int i = 0; i < animations.Count; i++)
                    {
                        statuses.Add(spy.TryGetColor("Brush" + i, out Color color));
                        samples.Add(color);
                    }
                }, sampleContext + ": read foreground samples");

                for (int i = 0; i < samples.Count; i++)
                {
                    var observation = sampleContext + ", brush " + (i + 1);
                    Verify.AreEqual(CompositionGetValueStatus.Succeeded, statuses[i], observation);
                    Verify.AreNotEqual(s_unsampled, samples[i], observation + ": expression was not evaluated.");
                }

                for (int i = 0; i < probes.Length; i++)
                {
                    var spriteBrushes = spritesByVisual[i];
                    for (int j = 0; j < spriteBrushes.Count; j++)
                    {
                        var (fillIndex, strokeIndex) = spriteBrushes[j];
                        Color? fill = fillIndex.HasValue ? samples[fillIndex.Value] : (Color?)null;
                        Color? stroke = strokeIndex.HasValue ? samples[strokeIndex.Value] : (Color?)null;
                        Verify.IsTrue(fill == expected[i] || stroke == expected[i],
                            $"{sampleContext}, visual {i + 1}, sprite {j + 1}: expected foreground {expected[i]}, fill {fill}, stroke {stroke}.");
                    }
                }
            }
            catch (Exception e)
            {
                sampleFailure = e;
                throw;
            }
            finally
            {
                try
                {
                    OnUI(() =>
                    {
                        var failures = new List<Exception>();
                        try
                        {
                            spy?.Dispose();
                        }
                        catch (Exception e)
                        {
                            failures.Add(e);
                        }
                        foreach (var expression in animations)
                        {
                            try
                            {
                                expression.Dispose();
                            }
                            catch (Exception e)
                            {
                                failures.Add(e);
                            }
                        }
                        if (failures.Count != 0)
                        {
                            throw new AggregateException("Foreground sample resources could not all be released.", failures);
                        }
                    }, sampleContext + ": foreground sample cleanup", runIfLate: true);
                }
                catch (Exception cleanupFailure) when (sampleFailure != null)
                {
                    throw new AggregateException("Foreground sampling and cleanup both failed.", sampleFailure, cleanupFailure);
                }
            }
        }

        private static void CollectSpriteShapes(Visual visual, List<CompositionSpriteShape> sprites)
        {
            if (visual is ShapeVisual shapeVisual)
            {
                foreach (var shape in shapeVisual.Shapes)
                {
                    CollectSpriteShapes(shape, sprites);
                }
            }
            if (visual is ContainerVisual container)
            {
                foreach (var child in container.Children)
                {
                    CollectSpriteShapes(child, sprites);
                }
            }
        }

        private static void CollectSpriteShapes(CompositionShape shape, List<CompositionSpriteShape> sprites)
        {
            if (shape is CompositionContainerShape container)
            {
                foreach (var child in container.Shapes)
                {
                    CollectSpriteShapes(child, sprites);
                }
            }
            else if (shape is CompositionSpriteShape sprite)
            {
                sprites.Add(sprite);
            }
        }

        private static void WaitForRenderFrames(string context)
        {
            var dispatcher = IdleSynchronizer.DispatcherQueue;
            if (dispatcher.HasThreadAccess)
            {
                throw new InvalidOperationException("Foreground sampling must not block the UI thread.");
            }

            var rendered = new TaskCompletionSource<Exception>(TaskCreationOptions.RunContinuationsAsynchronously);
            int retired = 0;
            int remaining = 10;
            bool subscribed = false; // Read and written only on the UI thread.
            string subscriptionOperation = context + ": foreground frame subscription";
            string unsubscriptionOperation = context + ": foreground frame unsubscription";
            EventHandler<object> onRendering = null;
            Action unsubscribe = () =>
            {
                if (subscribed)
                {
                    try
                    {
                        CompositionTarget.Rendering -= onRendering;
                    }
                    catch (Exception e)
                    {
                        throw new InvalidOperationException(unsubscriptionOperation + " failed.", e);
                    }
                    subscribed = false;
                }
            };
            onRendering = (sender, args) =>
            {
                RunOnUIThread.Execute(dispatcher, () =>
                {
                    try
                    {
                        if (Volatile.Read(ref retired) != 0)
                        {
                            // If dispatch timed out, a later frame can only remove its own handler.
                            unsubscribe();
                            return;
                        }
                        if (--remaining == 0)
                        {
                            unsubscribe();
                            rendered.TrySetResult(null);
                        }
                    }
                    catch (Exception e)
                    {
                        rendered.TrySetResult(e);
                    }
                });
            };

            bool completed = false;
            Exception waitFailure = null;
            try
            {
                OnUI(() =>
                {
                    if (Volatile.Read(ref retired) == 0)
                    {
                        try
                        {
                            CompositionTarget.Rendering += onRendering;
                        }
                        catch (Exception e)
                        {
                            throw new InvalidOperationException(subscriptionOperation + " failed.", e);
                        }
                        subscribed = true;
                    }
                }, subscriptionOperation);
                if (!rendered.Task.Wait(DefaultWaitTimeInMS))
                {
                    throw new TimeoutException(context + ": timed out waiting for Composition foreground sampling frames.");
                }
                var failure = rendered.Task.GetAwaiter().GetResult();
                if (failure != null)
                {
                    throw new InvalidOperationException(context + ": foreground render callback failed.", failure);
                }
                completed = true;
            }
            catch (Exception e)
            {
                waitFailure = e;
                throw;
            }
            finally
            {
                Interlocked.Exchange(ref retired, 1);
                rendered.TrySetCanceled();
                if (!completed)
                {
                    try
                    {
                        OnUI(unsubscribe, unsubscriptionOperation, runIfLate: true);
                    }
                    catch (Exception cleanupFailure) when (waitFailure != null)
                    {
                        throw new AggregateException(context + ": foreground frame wait and unsubscription both failed.", waitFailure, cleanupFailure);
                    }
                }
            }
        }

        private static void OnUI(Action action, string operation, bool runIfLate = false)
        {
            var dispatcher = IdleSynchronizer.DispatcherQueue;
            if (dispatcher.HasThreadAccess)
            {
                RunOnUIThread.Execute(dispatcher, action);
                return;
            }

            // Enter the normal RunOnUIThread path after a checked enqueue. On the UI thread
            // Execute runs inline; the caller's wait for the queue is bounded.
            const int queued = 0;
            const int started = 1;
            const int abandoned = 2;
            int dispatchState = queued;
            var completion = new TaskCompletionSource<Exception>(TaskCreationOptions.RunContinuationsAsynchronously);
            if (!dispatcher.TryEnqueue(() =>
            {
                if (Interlocked.CompareExchange(ref dispatchState, started, queued) != queued)
                {
                    return;
                }
                try
                {
                    RunOnUIThread.Execute(dispatcher, action);
                    completion.TrySetResult(null);
                }
                catch (Exception e)
                {
                    completion.TrySetResult(e);
                }
            }))
            {
                throw new InvalidOperationException("The UI dispatcher rejected " + operation + ".");
            }
            if (!completion.Task.Wait(DefaultWaitTimeInMS))
            {
                // Only abandon ordinary work while queued. Once the callback claims it, keep
                // its result observable; deferred teardown remains eligible even while queued.
                if (!runIfLate && Interlocked.CompareExchange(ref dispatchState, abandoned, queued) == queued)
                {
                    completion.TrySetCanceled();
                }
                else
                {
                    // The callback stores exceptions as results. Observe them even when completion
                    // races the timeout, without waiting or logging on the dispatcher.
                    _ = completion.Task.ContinueWith(task =>
                    {
                        if (task.Result != null)
                        {
                            ReportLateUiFailure(operation, task.Result);
                        }
                    }, CancellationToken.None, TaskContinuationOptions.OnlyOnRanToCompletion, TaskScheduler.Default);
                }
                throw new TimeoutException("Timed out waiting for " + operation + ".");
            }

            var failure = completion.Task.GetAwaiter().GetResult();
            if (failure != null)
            {
                ExceptionDispatchInfo.Capture(failure).Throw();
            }
        }

        private static void ReportLateUiFailure(string operation, Exception failure)
        {
            // A comment identifies the original method and step without changing another test's result.
            string message = "UI work failed after timeout (" + operation + ")";
            try
            {
                Log.Comment("{0}: {1}", message, failure);
            }
            catch (Exception loggingFailure)
            {
                // The original TAEF result may already be closed. This is diagnostic only.
                try
                {
                    global::System.Diagnostics.Trace.TraceWarning("{0}: {1} (TAEF logging failed: {2})", message, failure, loggingFailure);
                }
                catch (Exception)
                {
                    // A diagnostic sink must not throw from a late callback.
                }
            }
        }

        private sealed class HostedVisual
        {
            public HostedVisual(string context)
            {
                Context = context;
            }

            public string Context { get; }
            public IAnimatedVisual Visual;
            public Visual Root;
            public Border Host;

            public void DetachAndDispose(StackPanel parent, List<Exception> failures)
            {
                var border = Host;
                if (border != null)
                {
                    bool detached = TryTeardown(failures, Context + ": detach composition child",
                        () => ElementCompositionPreview.SetElementChildVisual(border, null));
                    bool removed = TryTeardown(failures, Context + ": remove host border",
                        () => parent.Children.Remove(border));
                    // Keep the border owned if an explicit close failed; final cleanup can still release it.
                    if (detached && removed)
                    {
                        Host = null;
                    }
                }

                var visual = Visual;
                // A failed Dispose may have partially closed the visual. Do not invoke it again in cleanup.
                Visual = null;
                if (visual != null)
                {
                    TryTeardown(failures, Context + ": dispose animated visual", () => visual.Dispose());
                }
            }
        }
    }
}
