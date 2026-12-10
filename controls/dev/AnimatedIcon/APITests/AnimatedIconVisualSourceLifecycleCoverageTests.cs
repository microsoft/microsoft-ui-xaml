// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Runtime.ExceptionServices;
using System.Threading.Tasks;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.AnimatedVisuals;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Windows.UI;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class AnimatedIconVisualSourceLifecycleCoverageTests : ApiTestBase
    {
        private static readonly Color s_defaultForeground = Color.FromArgb(255, 0, 0, 0);
        private static readonly Color s_initialForeground = Color.FromArgb(173, 18, 52, 86);
        private static readonly Color s_liveForeground = Color.FromArgb(255, 101, 67, 33);
        private static readonly Color s_replacementForeground = Color.FromArgb(209, 120, 31, 204);
        private static readonly Color s_ignoredForeground = Color.FromArgb(255, 232, 23, 119);

        [TestMethod]
        public void AcceptForegroundPersistsAcrossVisuals()
        {
            Verify.AreEqual(s_replacementForeground, ExerciseForegroundLifecycle(CreateAcceptSource),
                "Accept's replacement visual inherits the last foreground after the source's last visual closes.");
        }

        [TestMethod]
        public void BackForegroundPersistsAcrossVisuals()
        {
            Verify.AreEqual(s_replacementForeground, ExerciseForegroundLifecycle(CreateBackSource),
                "Back's replacement visual inherits the last foreground after the source's last visual closes.");
        }

        [TestMethod]
        public void FindForegroundPersistsAcrossVisuals()
        {
            Verify.AreEqual(s_replacementForeground, ExerciseForegroundLifecycle(CreateFindSource),
                "Find's replacement visual inherits the last foreground after the source's last visual closes.");
        }

        [TestMethod]
        public void ChevronUpDownSmallForegroundPersistsAcrossVisuals()
        {
            Verify.AreEqual(s_replacementForeground, ExerciseForegroundLifecycle(CreateChevronUpDownSmallSource),
                "ChevronUpDownSmall's replacement visual inherits the last foreground after the source's last visual closes.");
        }

        private static IAnimatedVisualSource2 CreateAcceptSource() => new AnimatedAcceptVisualSource();
        private static IAnimatedVisualSource2 CreateBackSource() => new AnimatedBackVisualSource();
        private static IAnimatedVisualSource2 CreateFindSource() => new AnimatedFindVisualSource();
        private static IAnimatedVisualSource2 CreateChevronUpDownSmallSource() => new AnimatedChevronUpDownSmallVisualSource();

        private Color ExerciseForegroundLifecycle(Func<IAnimatedVisualSource2> createSource)
        {
            IAnimatedVisualSource2 source = null;
            IAnimatedVisualSource2 independentSource = null;
            Compositor compositor = null;
            StackPanel panel = null;
            var first = new AttachedVisual("first");
            var sibling = new AttachedVisual("sibling");
            var independent = new AttachedVisual("independent");
            var replacement = new AttachedVisual("replacement");
            var visuals = new[] { first, sibling, independent, replacement };
            Exception scenarioFailure = null;

            try
            {
                OnUI(() =>
                {
                    compositor = CompositionTarget.GetCompositorForCurrentThread();
                    panel = new StackPanel { Orientation = Orientation.Horizontal };
                    Content = panel;
                    source = createSource();
                    independentSource = createSource();
                    source.SetColorProperty("Foreground", s_liveForeground);
                    source.SetColorProperty("Foreground", s_initialForeground);
                    source.SetColorProperty("", s_ignoredForeground);
                    source.SetColorProperty("foreground", s_ignoredForeground);
                    first.Attach(panel, compositor, source);
                    panel.UpdateLayout();
                });
                VerifyColors(compositor, "on first creation", (first, s_initialForeground));

                OnUI(() =>
                {
                    sibling.Attach(panel, compositor, source);
                    independent.Attach(panel, compositor, independentSource);
                    panel.UpdateLayout();
                });
                Verify.AreEqual(3, CountDistinctRoots(first, sibling, independent),
                    "Repeated creation and a separate source each produce an independent root.");
                VerifyColors(compositor, "after creation", (first, s_initialForeground),
                    (sibling, s_initialForeground), (independent, s_defaultForeground));

                OnUI(() => source.SetColorProperty("Foreground", s_liveForeground));
                VerifyColors(compositor, "after the live foreground update", (first, s_liveForeground),
                    (sibling, s_liveForeground), (independent, s_defaultForeground));

                OnUI(() => source.SetColorProperty("NotAThemeProperty", s_ignoredForeground));
                VerifyColors(compositor, "after the unsupported property write", (first, s_liveForeground),
                    (sibling, s_liveForeground), (independent, s_defaultForeground));

                bool firstClosed = false;
                bool siblingClosed = false;
                bool independentClosed = false;
                OnUI(() =>
                {
                    first.DetachAndDispose();
                    firstClosed = IsClosed(first.Root);
                    siblingClosed = IsClosed(sibling.Root);
                    independentClosed = IsClosed(independent.Root);
                });
                Verify.IsTrue(firstClosed, "Disposing the first visual closes its root synchronously.");
                Verify.IsFalse(siblingClosed, "Disposing the first visual does not close its sibling's root.");
                Verify.IsFalse(independentClosed, "Disposing the first visual does not close the separate source's root.");

                OnUI(() => source.SetColorProperty("Foreground", s_replacementForeground));
                VerifyColors(compositor, "after closing the first visual and updating foreground",
                    (sibling, s_replacementForeground), (independent, s_defaultForeground));
                OnUI(() =>
                {
                    sibling.DetachAndDispose();
                    siblingClosed = IsClosed(sibling.Root);
                    independentClosed = IsClosed(independent.Root);
                });
                Verify.IsTrue(siblingClosed, "The last visual from the source closes before replacement creation.");
                Verify.IsFalse(independentClosed, "Closing both visuals from one source leaves the separate source's root open.");

                // No intervening foreground write: the source must keep the value with no live visuals.
                OnUI(() =>
                {
                    replacement.Attach(panel, compositor, source);
                    panel.UpdateLayout();
                });
                Verify.AreEqual(4, CountDistinctRoots(visuals), "Replacement creation returns a new root.");
                ReadColors(compositor, new[] { replacement }, out var replacementColors);
                var colors = replacementColors[0];
                for (int i = 1; i < colors.Length; i++)
                {
                    Verify.AreEqual(s_replacementForeground, colors[i], "Replacement foreground brush " + i + " inherits the last update.");
                }
                return colors[0];
            }
            catch (Exception error)
            {
                scenarioFailure = error;
                throw;
            }
            finally
            {
                RunCleanup(scenarioFailure, () => OnUI(() =>
                {
                    var actions = new List<Action>();
                    foreach (var visual in visuals) { actions.Add(visual.DetachAndDispose); }
                    actions.Add(() => Content = null);
                    CleanupAll(actions);
                }));
            }
        }

        private static int CountDistinctRoots(params AttachedVisual[] visuals)
        {
            int count = 0;
            OnUI(() =>
            {
                var roots = new HashSet<Visual>();
                foreach (var visual in visuals) { roots.Add(visual.Root); }
                count = roots.Count;
            });
            return count;
        }

        private static void VerifyColors(Compositor compositor, string stage, params (AttachedVisual Visual, Color Expected)[] checks)
        {
            var visuals = Array.ConvertAll(checks, check => check.Visual);
            ReadColors(compositor, visuals, out var snapshots);
            for (int j = 0; j < checks.Length; j++)
            {
                var check = checks[j];
                var colors = snapshots[j];
                for (int i = 0; i < colors.Length; i++)
                {
                    Verify.AreEqual(check.Expected, colors[i], check.Visual.Name + " visual, foreground brush " + i + ", " + stage + ".");
                }
            }
        }

        // These assets are monochrome. Observe the public fill/stroke colors without asserting
        // a particular shape hierarchy, brush count, or choice of stroke versus fill.
        private static void ReadColors(Compositor compositor, AttachedVisual[] visuals, out Color[][] snapshots)
        {
            CompositionPropertySet spy = null;
            CompositionScopedBatch batch = null;
            var samples = new List<ColorKeyFrameAnimation>();
            var colors = new Color[visuals.Length][];
            string names = string.Join(", ", Array.ConvertAll(visuals, visual => visual.Name));
            var completed = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            void OnCompleted(object sender, CompositionBatchCompletedEventArgs args) => completed.TrySetResult(true);
            Exception samplingFailure = null;
            try
            {
                OnUI(() =>
                {
                    spy = compositor.CreatePropertySet();
                    for (int j = 0; j < visuals.Length; j++)
                    {
                        var brushes = new HashSet<CompositionColorBrush>();
                        FindBrushes(visuals[j].Root, brushes);
                        if (brushes.Count == 0)
                        {
                            throw new InvalidOperationException("No solid-color brushes on the " + visuals[j].Name + " visual.");
                        }
                        colors[j] = new Color[brushes.Count];
                        foreach (var brush in brushes)
                        {
                            spy.InsertColor("Color" + samples.Count, Color.FromArgb(0, 0, 0, 0));
                            var sample = compositor.CreateColorKeyFrameAnimation();
                            samples.Add(sample);
                            // One finite compositor-side read of the public brush color. The keyframes
                            // do not contain the expected color and completion is independent of its value.
                            sample.Duration = TimeSpan.FromMilliseconds(50);
                            sample.StopBehavior = AnimationStopBehavior.LeaveCurrentValue;
                            sample.SetReferenceParameter("brush", brush);
                            sample.InsertExpressionKeyFrame(1.0f, "brush.Color");
                        }
                    }
                    batch = compositor.CreateScopedBatch(CompositionBatchTypes.Animation);
                    batch.Completed += OnCompleted;
                    for (int i = 0; i < samples.Count; i++) { spy.StartAnimation("Color" + i, samples[i]); }
                    batch.End();
                });

                if (!completed.Task.Wait(DefaultWaitTimeInMS))
                {
                    throw new TimeoutException("The compositor did not complete the foreground samples for " + names + ".");
                }

                Task commit = null;
                OnUI(() =>
                {
                    for (int i = 0; i < samples.Count; i++) { spy.StopAnimation("Color" + i); }
                    commit = compositor.RequestCommitAsync().AsTask();
                });
                if (!commit.Wait(DefaultWaitTimeInMS))
                {
                    throw new TimeoutException("The compositor did not commit the foreground readback for " + names + ".");
                }

                OnUI(() =>
                {
                    int index = 0;
                    for (int j = 0; j < visuals.Length; j++)
                    {
                        for (int i = 0; i < colors[j].Length; i++)
                        {
                            var status = spy.TryGetColor("Color" + index++, out colors[j][i]);
                            if (status != CompositionGetValueStatus.Succeeded)
                            {
                                throw new InvalidOperationException("Reading " + visuals[j].Name + " foreground brush " + i + " returned " + status + ".");
                            }
                        }
                    }
                });
                snapshots = colors;
            }
            catch (Exception error)
            {
                samplingFailure = error;
                throw;
            }
            finally
            {
                RunCleanup(samplingFailure, () => OnUI(() =>
                {
                    var actions = new List<Action>();
                    if (batch != null)
                    {
                        actions.Add(() => batch.Completed -= OnCompleted);
                        actions.Add(() => { if (!batch.IsEnded) { batch.End(); } });
                        actions.Add(batch.Dispose);
                    }
                    if (spy != null) { actions.Add(spy.Dispose); }
                    foreach (var sample in samples) { actions.Add(sample.Dispose); }
                    CleanupAll(actions);
                }));
            }
        }

        private static void FindBrushes(Visual root, HashSet<CompositionColorBrush> brushes)
        {
            var visuals = new Stack<Visual>();
            var shapes = new Stack<CompositionShape>();
            visuals.Push(root);
            while (visuals.Count > 0)
            {
                var visual = visuals.Pop();
                if (visual is ShapeVisual shapeVisual)
                {
                    foreach (var shape in shapeVisual.Shapes) { shapes.Push(shape); }
                }
                if (visual is ContainerVisual container)
                {
                    foreach (var child in container.Children) { visuals.Push(child); }
                }
            }
            while (shapes.Count > 0)
            {
                var shape = shapes.Pop();
                if (shape is CompositionContainerShape container)
                {
                    foreach (var child in container.Shapes) { shapes.Push(child); }
                }
                else if (shape is CompositionSpriteShape sprite)
                {
                    if (sprite.FillBrush is CompositionColorBrush fill) { brushes.Add(fill); }
                    if (sprite.StrokeBrush is CompositionColorBrush stroke) { brushes.Add(stroke); }
                }
            }
        }

        private static void RunCleanup(Exception primaryFailure, Action cleanup)
        {
            try { cleanup(); }
            catch (Exception cleanupFailure) when (primaryFailure != null)
            {
                throw new AggregateException("The test failed and cleanup also failed.", primaryFailure, cleanupFailure);
            }
        }

        private static void CleanupAll(IEnumerable<Action> actions)
        {
            var errors = new List<Exception>();
            foreach (var action in actions)
            {
                try { action(); }
                catch (Exception error) { errors.Add(error); }
            }
            if (errors.Count > 0) { throw new AggregateException("Cleaning up composition test resources.", errors); }
        }

        private static bool IsClosed(Visual root)
        {
            const int RoEClosed = unchecked((int)0x80000013);
            try
            {
                _ = root.Size;
                return false;
            }
            catch (Exception e) when (e is ObjectDisposedException || e.HResult == RoEClosed)
            {
                return true;
            }
        }

        private static void OnUI(Action action)
        {
            ExceptionDispatchInfo failure = null;
            RunOnUIThread.Execute(() =>
            {
                try { action(); }
                catch (Exception e) { failure = ExceptionDispatchInfo.Capture(e); }
            });
            failure?.Throw();
        }

        private sealed class AttachedVisual
        {
            private Border _host;
            private IAnimatedVisual _visual;

            public AttachedVisual(string name) { Name = name; }
            public string Name { get; }
            public Visual Root { get; private set; }

            public void Attach(StackPanel panel, Compositor compositor, IAnimatedVisualSource2 source)
            {
                _visual = source.TryCreateAnimatedVisual(compositor, out object diagnostics);
                if (_visual == null || diagnostics != null)
                {
                    throw new InvalidOperationException("Creating the " + Name + " visual should return a visual and null diagnostics. " +
                        "Returned visual: " + (_visual != null) + "; diagnostics: " + diagnostics + ".");
                }
                Root = _visual.RootVisual ?? throw new InvalidOperationException("The " + Name + " visual has no root.");
                _host = new Border { Width = 48, Height = 48 };
                panel.Children.Add(_host);
                ElementCompositionPreview.SetElementChildVisual(_host, Root);
            }

            public void DetachAndDispose()
            {
                var host = _host;
                var visual = _visual;
                _host = null;
                _visual = null;
                CleanupAll(new Action[]
                {
                    () => { if (host != null) { ElementCompositionPreview.SetElementChildVisual(host, null); } },
                    () => visual?.Dispose()
                });
            }
        }
    }
}
