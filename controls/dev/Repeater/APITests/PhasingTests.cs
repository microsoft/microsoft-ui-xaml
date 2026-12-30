// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Private.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    using ElementFactory = Microsoft.UI.Xaml.Controls.ElementFactory;

    // Bug 17377723: crash in CControlTemplate::CreateXBindConnector in RS5.
    [TestClass]
    public partial class PhasingTests : ApiTestBase
    {
        const int expectedLastRealizedIndex = 8;

        [TestMethod]
        public void ValidatePhaseInvokeAndOrdering()
        {
            ItemsRepeater repeater = null;
            int numPhases = 6; // 0 to 5
            ManualResetEvent buildTreeCompleted = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var itemTemplate = (DataTemplate)XamlReader.Load(
                       @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Button Width='100' Height='100'/>
                        </DataTemplate>");
                repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, 10),
                    ItemTemplate = new CustomElementFactory(numPhases),
                    Layout = new StackLayout(),
                };
                
                repeater.ElementPrepared += (sender, args) =>
                {
                    if (args.Index == expectedLastRealizedIndex)
                    {
                        Log.Comment("Item 8 Created!" );
                        RepeaterTestHooks.BuildTreeCompleted += (sender1, args1) =>
                        {
                            buildTreeCompleted.Set();
                        };
                    }
                };

                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 400,
                    ScrollViewer = new ScrollViewer
                    {
                        Content = repeater
                    }
                };

                // CompositionTarget.Rendering += (sender, args) => { Log.Comment("Rendering"); }; // debugging aid
            });

            if(buildTreeCompleted.WaitOne(TimeSpan.FromMilliseconds(2000)))
            {
                RunOnUIThread.Execute(() =>
                {
                    var calls = ElementPhasingManager.ProcessedCalls;

                    Verify.AreEqual(9, calls.Count);
                    calls[0].RemoveAt(0); // Remove the create we did for first measure.
                    foreach (var index in calls.Keys)
                    {
                        var phases = calls[index];
                        Verify.AreEqual(6, phases.Count);
                        for (int i = 0; i < phases.Count; i++)
                        {
                            Verify.AreEqual(i, phases[i]);
                        }
                    }

                    ElementPhasingManager.ProcessedCalls.Clear();
                });
            }
            else
            {
                Verify.Fail("Failed on waiting on build tree.");
            }
        }

        [TestMethod]
        public void ValidateXBindWithoutPhasing()
        {
            ItemsRepeater repeater = null;
            int numPhases = 1; // Just Phase 0 for x:Bind
            ManualResetEvent ElementLoadedCompleted = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var itemTemplate = (DataTemplate)XamlReader.Load(
                       @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Button Width='100' Height='100'/>
                        </DataTemplate>");
                repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, 10),
                    ItemTemplate = new CustomElementFactory(numPhases),
                    Layout = new StackLayout(),
                };

                repeater.ElementPrepared += (sender, args) =>
                {
                    if (args.Index == expectedLastRealizedIndex)
                    {
                        Log.Comment("Item 8 Created!");
                        ElementLoadedCompleted.Set();
                    }
                };

                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 400,
                    ScrollViewer = new ScrollViewer
                    {
                        Content = repeater
                    }
                };
            });

            if(ElementLoadedCompleted.WaitOne(TimeSpan.FromMilliseconds(2000)))
            {
                RunOnUIThread.Execute(() =>
                {
                    var calls = ElementPhasingManager.ProcessedCalls;

                    Verify.AreEqual(calls.Count, 9);
                    calls[0].RemoveAt(0); // Remove the create we did for first measure.
                    foreach (var index in calls.Keys)
                    {
                        var phases = calls[index];
                        Verify.AreEqual(1, phases.Count); // Just phase 0
                    }

                    ElementPhasingManager.ProcessedCalls.Clear();
                });
            }
            else
            {
                Verify.Fail("Failed on waiting on build tree.");
            }
        }

        // Scenario: realize items whose phased bindings (four phases each) take about 15 ms per phase, so the total phase
        //           work is far larger than one frame's budget.
        // Expected: every realized item still receives phases 0 to 3 in increasing order, and the work is spread over
        //           several frames instead of blocking one.
        // A failure means: slow x:Phase bindings would freeze the UI thread or leave items partially bound.
        [TestMethod]
        [TestProperty("Description", "Verifies phased binding work that exceeds a frame budget is spread over several frames and still completes every phase in order.")]
        public void ValidateSlowPhasesAreSpreadOverFrames()
        {
            const int phaseCount = 4;
            const int itemCount = 6;
            var calls = new Dictionary<int, List<int>>();
            var frames = new HashSet<int>();
            int frame = 0;
            var allPhasesDone = new ManualResetEvent(false);
            EventHandler<object> onRendering = (s, e) => frame++;

            RunOnUIThread.Execute(() =>
            {
                CompositionTarget.Rendering += onRendering;
                Action<int, int> record = (item, phase) =>
                {
                    if (!calls.ContainsKey(item))
                    {
                        calls[item] = new List<int>();
                    }
                    calls[item].Add(phase);
                    if (phase > 0)
                    {
                        frames.Add(frame);
                    }
                    if (calls.Count == itemCount && calls.Values.All(phases => phases.Count(p => p == phaseCount - 1) > 0))
                    {
                        allPhasesDone.Set();
                    }
                };

                var repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, itemCount),
                    ItemTemplate = new SlowPhasedElementFactory(phaseCount, record),
                    Layout = new StackLayout(),
                };
                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 400,
                    ScrollViewer = new ScrollViewer { Content = repeater }
                };
            });

            bool completed = allPhasesDone.WaitOne(TimeSpan.FromSeconds(10));
            RunOnUIThread.Execute(() =>
            {
                CompositionTarget.Rendering -= onRendering;
                foreach (var entry in calls)
                {
                    Log.Comment($"Item {entry.Key}: phases {string.Join(",", entry.Value)}");
                }
                Log.Comment("Frames with phase work: " + frames.Count);
                Verify.IsTrue(completed, "Every item reached its last phase.");
                foreach (var entry in calls)
                {
                    var distinct = entry.Value.Distinct().ToList();
                    Verify.AreEqual(phaseCount, distinct.Count, $"Item {entry.Key} received every phase.");
                    for (int i = 1; i < distinct.Count; i++)
                    {
                        Verify.IsGreaterThan(distinct[i], distinct[i - 1], $"Item {entry.Key} phases increase.");
                    }
                }
                Verify.IsGreaterThan(frames.Count, 1, "The slow phase work was spread over several frames.");
                Content = null;
            });
        }

        // Scenario: the item template has no x:Bind, and an ElementPrepared handler attaches a data template component to
        //           each newly prepared element (three phases for odd items, a single phase for even items).
        // Expected: the repeater still phases those components: each one is recycled and then gets phase 0 with its item
        //           and index; odd items then get phases 1 and 2, in order and with the same item; even items get no
        //           further phase.
        // A failure means: components attached while an element is prepared (as code-generated or custom binding helpers
        //                  can do) would never be bound.
        [TestMethod]
        [TestProperty("Description", "Verifies a data template component attached in ElementPrepared receives Recycle, phase 0 with its item and index, and its later phases.")]
        public void ValidateDataTemplateComponentSetInElementPreparedIsPhased()
        {
            const int itemCount = 6;
            var items = Enumerable.Range(0, itemCount).Select(i => new PhasedItem(i)).ToList();
            var calls = new List<PhaseCall>();
            var lastPhasesDone = new ManualResetEvent(false);
            ItemsRepeater repeater = null;
            int attachedCount = 0;
            Action onCall = () =>
            {
                var oddItemsDone = calls.Where(c => !c.IsRecycle && c.Phase == 2).Select(c => ((PhasedItem)c.Item).Value).Distinct().Count();
                if (oddItemsDone == itemCount / 2)
                {
                    lastPhasesDone.Set();
                }
            };
            global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> onPrepared = (sender, args) =>
            {
                if (XamlBindingHelper.GetDataTemplateComponent(args.Element) == null)
                {
                    attachedCount++;
                    int phaseCount = args.Index % 2 == 1 ? 3 : 1;
                    XamlBindingHelper.SetDataTemplateComponent(args.Element, new RecordingPhasedComponent(phaseCount, calls, onCall));
                }
            };

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater() {
                    ItemsSource = items,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Button Width='100' Height='50'/>
                        </DataTemplate>"),
                    Layout = new StackLayout(),
                };
                repeater.ElementPrepared += onPrepared;
                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 400,
                    ScrollViewer = new ScrollViewer { Content = repeater }
                };
            });

            bool completed = lastPhasesDone.WaitOne(TimeSpan.FromSeconds(10));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                repeater.ElementPrepared -= onPrepared;
                foreach (var call in calls)
                {
                    Log.Comment(call.IsRecycle ? $"Component {call.Component.Id}: Recycle" : $"Component {call.Component.Id}: phase {call.Phase} item {((PhasedItem)call.Item)?.Value} index {call.ItemIndex}");
                }
                Verify.IsTrue(completed, "Every odd item reached its last phase.");
                Verify.IsGreaterThanOrEqual(attachedCount, itemCount, "A component was attached for every item.");

                for (int i = 0; i < itemCount; i++)
                {
                    var element = repeater.TryGetElement(i);
                    Verify.IsNotNull(element, $"Item {i} is realized.");
                    var component = XamlBindingHelper.GetDataTemplateComponent(element) as RecordingPhasedComponent;
                    Verify.IsNotNull(component, $"Item {i} has the attached component.");
                    var componentCalls = calls.Where(c => c.Component == component).ToList();
                    Verify.IsGreaterThanOrEqual(componentCalls.Count, 2, $"Item {i}'s component was called.");
                    Verify.IsTrue(componentCalls[0].IsRecycle, $"Item {i}'s component is recycled first.");
                    Verify.IsFalse(componentCalls[1].IsRecycle);
                    Verify.AreEqual(0, componentCalls[1].Phase, $"Item {i}'s component then gets phase 0.");

                    int lastPhase0 = componentCalls.FindLastIndex(c => !c.IsRecycle && c.Phase == 0);
                    Verify.IsTrue(componentCalls[lastPhase0 - 1].IsRecycle, "Phase 0 follows a Recycle.");
                    Verify.AreSame(items[i], componentCalls[lastPhase0].Item, $"Phase 0 binds item {i}.");
                    Verify.AreEqual(i, componentCalls[lastPhase0].ItemIndex, $"Phase 0 gets index {i}.");

                    var laterPhases = componentCalls.Skip(lastPhase0 + 1).ToList();
                    Verify.IsFalse(laterPhases.Any(c => c.IsRecycle), "No Recycle after the last phase 0.");
                    var expectedPhases = i % 2 == 1 ? new int[] { 1, 2 } : new int[0];
                    Verify.AreEqual(string.Join(",", expectedPhases), string.Join(",", laterPhases.Select(c => c.Phase)), $"Item {i}'s later phases.");
                    foreach (var call in laterPhases)
                    {
                        Verify.AreSame(items[i], call.Item, $"Phase {call.Phase} binds item {i}.");
                    }
                }

                Content = null;
            });
        }

        // Scenario: with every item realized (virtualization disabled) and the view scrolled to the end, switch to an
        //           item template whose elements have two phases, so that all elements wait for phase 1 at once and the
        //           elements at the end of the list (the visible ones) were created last.
        // Expected: every element whose bounds intersect the viewport gets phase 1 before any element outside it.
        // A failure means: x:Phase work would be spent on off-screen items first and visible items would stay partially
        //                  bound longer.
        [TestMethod]
        [TestProperty("Description", "Verifies pending phase work is done first for the elements in the visible window.")]
        public void ValidatePendingPhasesInVisibleWindowRunFirst()
        {
            const int itemCount = 12;
            var items = Enumerable.Range(0, itemCount).Select(i => new PhasedItem(i)).ToList();
            var calls = new List<PhaseCall>();
            var phase1Order = new List<int>();
            var allPhase1Done = new ManualResetEvent(false);
            var viewChanged = new ManualResetEvent(false);
            ItemsRepeater repeater = null;
            ScrollViewer scrollViewer = null;
            Action onCall = () =>
            {
                var last = calls[calls.Count - 1];
                if (!last.IsRecycle && last.Phase == 1)
                {
                    phase1Order.Add(((PhasedItem)last.Item).Value);
                    if (phase1Order.Count == itemCount)
                    {
                        allPhase1Done.Set();
                    }
                }
            };
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater() {
                    ItemsSource = items,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Border Width='100' Height='50'/>
                        </DataTemplate>"),
                    Layout = new StackLayout() { IsVirtualizationEnabled = false },
                    VerticalCacheLength = 0
                };
                scrollViewer = new ScrollViewer() { Content = repeater, Width = 200, Height = 225 };
                scrollViewer.ViewChanged += onViewChanged;
                Content = scrollViewer;
                Content.UpdateLayout();
                Log.Comment($"Extent {scrollViewer.ExtentHeight}, viewport {scrollViewer.ViewportHeight}, scrollable {scrollViewer.ScrollableHeight}");
                Verify.IsGreaterThan(scrollViewer.ScrollableHeight, 0.0, "Precondition: the items overflow the viewport.");
                scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight, null, disableAnimation: true);
            });

            Verify.IsTrue(viewChanged.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Layout rounding at non-100% display scales changes the measured 50px item height, so the expectations
                // below use the ScrollViewer's extent and viewport and the items' measured sizes.
                Verify.IsLessThan(Math.Abs(scrollViewer.ScrollableHeight - scrollViewer.VerticalOffset), 1.0 / repeater.XamlRoot.RasterizationScale + 0.001, "Scrolled to the end.");
                repeater.ItemTemplate = new RecordingPhasedElementFactory(2, calls, onCall);
                Content.UpdateLayout();
            });

            bool completed = allPhase1Done.WaitOne(TimeSpan.FromSeconds(10));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                double viewportTop = scrollViewer.VerticalOffset;
                double viewportBottom = viewportTop + scrollViewer.ViewportHeight;
                Log.Comment($"Viewport: {viewportTop} - {viewportBottom}; phase 1 order: {string.Join(",", phase1Order)}");
                Verify.IsTrue(completed, "Every element got phase 1.");
                Verify.AreEqual(itemCount, phase1Order.Distinct().Count(), "Each element got phase 1 once.");

                var visible = new List<int>();
                double expectedTop = 0;
                double positionTolerance = 0.5 / repeater.XamlRoot.RasterizationScale + 0.001;
                for (int i = 0; i < itemCount; i++)
                {
                    var element = repeater.TryGetElement(i);
                    Verify.IsNotNull(element, $"Item {i} is realized.");
                    double top = element.TransformToVisual(repeater).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                    double height = element.DesiredSize.Height;
                    Verify.IsLessThan(Math.Abs(expectedTop - top), positionTolerance, $"Item {i} is placed after the measured items before it.");
                    expectedTop += height;
                    if (top + height > viewportTop && top < viewportBottom)
                    {
                        visible.Add(i);
                    }
                }
                Log.Comment("Visible items: " + string.Join(",", visible));
                Verify.IsGreaterThan(visible.Count, 0);
                Verify.IsLessThan(visible.Count, itemCount);
                int lastVisible = visible.Max(i => phase1Order.IndexOf(i));
                int firstHidden = Enumerable.Range(0, itemCount).Except(visible).Min(i => phase1Order.IndexOf(i));
                Verify.IsLessThan(lastVisible, firstHidden, "Visible elements get phase 1 before the elements outside the viewport.");

                scrollViewer.ViewChanged -= onViewChanged;
                Content = null;
            });
        }

        private sealed partial class PhasedItem
        {
            public PhasedItem(int value)
            {
                Value = value;
            }

            public int Value { get; }

            public override string ToString()
            {
                return "Item " + Value;
            }
        }

        private sealed class PhaseCall
        {
            public RecordingPhasedComponent Component { get; set; }
            public bool IsRecycle { get; set; }
            public object Item { get; set; }
            public int ItemIndex { get; set; }
            public int Phase { get; set; }
        }

        // Records Recycle and ProcessBindings calls; phases run from 0 to phaseCount - 1.
        private partial class RecordingPhasedComponent : IDataTemplateComponent
        {
            private static int s_nextId;
            private readonly int _phaseCount;
            private readonly List<PhaseCall> _calls;
            private readonly Action _onCall;

            public RecordingPhasedComponent(int phaseCount, List<PhaseCall> calls, Action onCall)
            {
                _phaseCount = phaseCount;
                _calls = calls;
                _onCall = onCall;
                Id = ++s_nextId;
            }

            public int Id { get; }

            public void Recycle()
            {
                _calls.Add(new PhaseCall() { Component = this, IsRecycle = true, Phase = -1 });
                _onCall?.Invoke();
            }

            public void ProcessBindings(object item, int itemIndex, int phase, out int nextPhase)
            {
                _calls.Add(new PhaseCall() { Component = this, Item = item, ItemIndex = itemIndex, Phase = phase });
                nextPhase = phase >= _phaseCount - 1 ? -1 : phase + 1;
                _onCall?.Invoke();
            }
        }

        private partial class RecordingPhasedElementFactory : ElementFactory
        {
            private readonly int _phaseCount;
            private readonly List<PhaseCall> _calls;
            private readonly Action _onCall;

            public RecordingPhasedElementFactory(int phaseCount, List<PhaseCall> calls, Action onCall)
            {
                _phaseCount = phaseCount;
                _calls = calls;
                _onCall = onCall;
            }

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                var element = new Border() { Width = 100, Height = 50 };
                XamlBindingHelper.SetDataTemplateComponent(element, new RecordingPhasedComponent(_phaseCount, _calls, _onCall));
                return element;
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
            }
        }

        // Scenario: a repeater with phased items registers its phase work, its items are removed and the repeater is
        //           released before that work runs. A Rendering handler that uses up each frame's budget holds the work back.
        // Expected: the work does nothing when it finally runs.
        // A failure means: the phase work writes to the released repeater. Without page heap that write can go unnoticed.
        [TestMethod]
        [TestProperty("Description", "Verifies that phase work registered by an ItemsRepeater is dropped when the repeater is released before the work runs.")]
        public void ValidatePhaseWorkIsDroppedWhenRepeaterIsReleased()
        {
            int laterPhaseCount = 0;
            WeakReference repeaterRef = null;
            var workDone = new ManualResetEvent(false);
            EventHandler<object> onRendering = (s, e) => Thread.Sleep(60);
            global::Windows.Foundation.TypedEventHandler<object, object> onBuildTreeCompleted = (s, e) => workDone.Set();

            RunOnUIThread.Execute(() =>
            {
                CompositionTarget.Rendering += onRendering;
                RepeaterTestHooks.BuildTreeCompleted += onBuildTreeCompleted;
                repeaterRef = RealizePhasedItemsThenClearRepeater((item, phase) => { if (phase > 0) { laterPhaseCount++; } });
            });

            for (int i = 0; i < 20 && repeaterRef.IsAlive; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                Thread.Sleep(100);
                RunOnUIThread.Execute(() => { });
            }

            bool isWorkDoneBeforeRelease = workDone.WaitOne(0);
            RunOnUIThread.Execute(() => { CompositionTarget.Rendering -= onRendering; });
            Verify.IsFalse(repeaterRef.IsAlive, "Precondition: the repeater was released.");
            Verify.IsFalse(isWorkDoneBeforeRelease, "Precondition: the phase work was still pending when the repeater was released.");

            Verify.IsTrue(workDone.WaitOne(TimeSpan.FromSeconds(10)), "The pending work ran.");
            RunOnUIThread.Execute(() =>
            {
                RepeaterTestHooks.BuildTreeCompleted -= onBuildTreeCompleted;
                Verify.AreEqual(0, laterPhaseCount, "No phase ran for the released repeater.");
            });
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private WeakReference RealizePhasedItemsThenClearRepeater(Action<int, int> record)
        {
            var repeater = new ItemsRepeater()
            {
                ItemsSource = Enumerable.Range(0, 3),
                ItemTemplate = new SlowPhasedElementFactory(3, record),
                Layout = new StackLayout(),
            };
            Content = repeater;
            Content.UpdateLayout();
            repeater.ItemsSource = null;
            Content.UpdateLayout();
            Content = null;
            return new WeakReference(repeater);
        }

        private partial class SlowPhasedElementFactory : ElementFactory
        {
            private readonly int _phaseCount;
            private readonly Action<int, int> _record;

            public SlowPhasedElementFactory(int phaseCount, Action<int, int> record)
            {
                _phaseCount = phaseCount;
                _record = record;
            }

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                var element = new Button() { Width = 100, Height = 50 };
                XamlBindingHelper.SetDataTemplateComponent(element, new SlowPhasingComponent(_phaseCount, _record));
                return element;
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
            }
        }

        private partial class SlowPhasingComponent : IDataTemplateComponent
        {
            private readonly int _phaseCount;
            private readonly Action<int, int> _record;
            private int _item = -1;

            public SlowPhasingComponent(int phaseCount, Action<int, int> record)
            {
                _phaseCount = phaseCount;
                _record = record;
            }

            public void Recycle()
            {
            }

            public void ProcessBindings(object item, int itemIndex, int phase, out int nextPhase)
            {
                if (phase == 0)
                {
                    _item = (int)item;
                }
                else
                {
                    Thread.Sleep(15);
                }

                _record(_item, phase);
                nextPhase = phase >= _phaseCount - 1 ? -1 : phase + 1;
            }
        }

        private partial class CustomElementFactory : ElementFactory
        {
            private int _numPhases;
            private RecyclePool _recyclePool = new RecyclePool();
            private string key = "foobar";

            public CustomElementFactory(int numPhases)
            {
                _numPhases = numPhases;
            }

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                var element = _recyclePool.TryGetElement(key, args.Parent);
                if (element == null)
                {
                    element = new Button() { Width = 100, Height = 100 };
                }

                var elementManager = new ElementPhasingManager(_numPhases);
                XamlBindingHelper.SetDataTemplateComponent(element, elementManager);
                return element;
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
                XamlBindingHelper.GetDataTemplateComponent(args.Element).Recycle();
                _recyclePool.PutElement(args.Element, key, args.Parent);
            }
        }

        private partial class ElementPhasingManager : IDataTemplateComponent
        {
            private int _numPhases = 1; // Default is just phase 0
            private int _data = -1;

            public List<int> Data { get; private set; }
            public bool IsCleared { get; private set; }

            // data index -> list<phases>
            public static Dictionary<int, List<int>> ProcessedCalls { get; set; }

            public ElementPhasingManager(int numPhases)
            {
                _numPhases = numPhases;
            }

            public void Recycle()
            {
                IsCleared = true;
                Log.Comment(string.Format("Recycle Index:{0}", _data));
            }

            public void ProcessBindings(object item, int itemIndex, int phase, out int nextPhase)
            {
                if (Data == null)
                {
                    Data = new List<int>();
                }

                if (ProcessedCalls == null)
                {
                    ProcessedCalls = new Dictionary<int, List<int>>();
                }

                _data = (int)item;
                Data.Add(_data);
                if (!ProcessedCalls.ContainsKey(_data))
                {
                    ProcessedCalls.Add(_data, new List<int>());
                }

                ProcessedCalls[_data].Add(phase);

                nextPhase = phase >= _numPhases -1 ? -1 : phase + 1;
                Log.Comment(string.Format("Index:{0}  Phase:{1}  NextPhase:{2}", item.ToString(), phase, nextPhase));
            }
        }
    }
}
