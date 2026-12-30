// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using System.Threading.Tasks;
using System.Threading;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using System.Xml.Linq;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public class ItemCollectionTransitionProviderTests : ApiTestBase
    {
        
        [TestMethod]
        [TestProperty("Ignore", "True")] // Task 35797826: ElementAnimatorTests.ValidateElementAnimator test disabled
        public void ValidateItemCollectionTransitionProvider()
        {
            ItemsRepeater repeater = null;
            ItemCollectionTransitionProviderDerived transitionProvider = null;
            var data = new ObservableCollection<string>(Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)));
            var renderingEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory();
                elementFactory.RecyclePool = new RecyclePool();
                elementFactory.Templates["Item"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'> 
                          <TextBlock Text='{Binding}' Height='50' />
                      </DataTemplate>");

                CompositionTarget.Rendering += (sender, args) =>
                {
                    renderingEvent.Set();
                };

                repeater = new ItemsRepeater()
                {
                    ItemsSource = data,
                    ItemTemplate = elementFactory,
                };

                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 800,
                    ScrollViewer = new ScrollViewer
                    {
                        Content = repeater
                    }
                };
            });

            IdleSynchronizer.Wait();
            Verify.IsTrue(renderingEvent.WaitOne(), "Waiting for rendering event");

            List<CallInfo> addCalls = new();
            List<CallInfo> removeCalls = new();
            List<CallInfo> moveCalls = new();
            RunOnUIThread.Execute(() =>
            {
                transitionProvider = new ItemCollectionTransitionProviderDerived()
                {
                    ShouldAnimateFunc = (ItemCollectionTransition transition) => true,
                    StartTransitionsFunc = (IList<ItemCollectionTransition> transitions) =>
                    {
                        foreach (var transition in transitions)
                        {
                            var progress = transition.Start();

                            switch (transition.Operation)
                            {
                                case ItemCollectionTransitionOperation.Add:
                                    addCalls.Add(new CallInfo(repeater.GetElementIndex(progress.Element), transition));
                                    break;
                                case ItemCollectionTransitionOperation.Remove:
                                    removeCalls.Add(new CallInfo(repeater.GetElementIndex(progress.Element), transition));
                                    break;
                                case ItemCollectionTransitionOperation.Move:
                                    moveCalls.Add(new CallInfo(repeater.GetElementIndex(progress.Element), transition));
                                    break;
                            }

                            progress.Complete();
                        }
                    }
                };
                repeater.ItemTransitionProvider = transitionProvider;

                renderingEvent.Reset();
                data.Insert(0, "new item");
                data.RemoveAt(2);
            });

            Verify.IsTrue(renderingEvent.WaitOne(), "Waiting for rendering event");
            IdleSynchronizer.Wait();

            Verify.AreEqual(1, addCalls.Count);
            var call = addCalls[0];
            Verify.AreEqual(0, call.Index);
            Verify.AreEqual(ItemCollectionTransitionTriggers.CollectionChangeAdd, call.Transition.Triggers);

            Verify.AreEqual(1, removeCalls.Count);
            call = removeCalls[0];
            Verify.AreEqual(-1, call.Index); // not in the repeater anymore
            Verify.AreEqual(ItemCollectionTransitionTriggers.CollectionChangeRemove, call.Transition.Triggers);

            Verify.AreEqual(1, moveCalls.Count);
            call = moveCalls[0];
            Verify.AreEqual(1, call.Index);
            Verify.AreEqual(ItemCollectionTransitionTriggers.CollectionChangeAdd | ItemCollectionTransitionTriggers.CollectionChangeRemove, call.Transition.Triggers);
            Verify.AreEqual(0, call.Transition.OldBounds.Y);
            Verify.AreEqual(50, call.Transition.NewBounds.Y);

            addCalls.Clear();
            removeCalls.Clear();
            moveCalls.Clear();

            // Hookup just for show animations and validate.
            RunOnUIThread.Execute(() =>
            {
                transitionProvider.ShouldAnimateFunc = (ItemCollectionTransition transition) => transition.Operation == ItemCollectionTransitionOperation.Add;

                renderingEvent.Reset();
                data.Insert(0, "new item");
                data.RemoveAt(2);
            });

            Verify.IsTrue(renderingEvent.WaitOne(), "Waiting for rendering event");
            IdleSynchronizer.Wait();

            Verify.AreEqual(1, addCalls.Count);
            call = addCalls[0];
            Verify.AreEqual(0, call.Index);
            Verify.AreEqual(ItemCollectionTransitionTriggers.CollectionChangeAdd, call.Transition.Triggers);

            Verify.AreEqual(0, removeCalls.Count);
            Verify.AreEqual(0, moveCalls.Count);
        }

        // Scenario: give an ItemsRepeater a transition provider that declines to animate, insert an item, then start and
        //           complete the reported transition by hand, and complete it again after unsubscribing.
        // Expected: TransitionCompleted reports an Add transition for the new element without it being started; Start()
        //           marks it started and returns a progress object for the same transition and element whose Complete()
        //           raises TransitionCompleted again; a removed handler is not called; every transition object reports its
        //           runtime class name.
        // A failure means: apps animating item additions could miss completion notifications and leave items stuck.
        [TestMethod]
        [TestProperty("Description", "Verifies the ItemCollectionTransition lifecycle: TransitionCompleted, HasStarted, Start/Complete and handler removal.")]
        public void VerifyTransitionLifecycleWithoutAnimation()
        {
            ItemsRepeater repeater = null;
            ItemCollectionTransitionProviderDerived provider = null;
            var data = new ObservableCollection<string>(Enumerable.Range(0, 3).Select(i => "Item #" + i));
            var completed = new List<ItemCollectionTransitionCompletedEventArgs>();
            var completedEvent = new AutoResetEvent(false);
            UIElement insertedElement = null;
            TypedEventHandler<ItemCollectionTransitionProvider, ItemCollectionTransitionCompletedEventArgs> onCompleted = (sender, args) =>
            {
                completed.Add(args);
                if (insertedElement != null && args.Element == insertedElement)
                {
                    completedEvent.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                provider = new ItemCollectionTransitionProviderDerived() { ShouldAnimateFunc = (transition) => false };
                provider.TransitionCompleted += onCompleted;
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    ItemTransitionProvider = provider,
                    ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                };
                Content = repeater;
                Content.UpdateLayout();
                Verify.AreSame(provider, repeater.ItemTransitionProvider);
                completed.Clear();
                data.Insert(0, "New");
                Content.UpdateLayout();
                insertedElement = repeater.TryGetElement(0);
                Verify.IsNotNull(insertedElement);
            });

            // Bounded wait: if TransitionCompleted never arrives (for example because the provider never schedules its batch),
            // log it and fail with an explicit message instead of continuing.
            bool insertCompleted = completedEvent.WaitOne(DefaultWaitTimeInMS);
            Log.Comment("TransitionCompleted for the inserted element arrived: " + insertCompleted);
            Verify.IsTrue(insertCompleted, "TransitionCompleted was not raised for the inserted element within " + DefaultWaitTimeInMS + "ms.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Transitions queued for the initially loaded items may complete in the same frame, so look for the one
                // reported for the inserted element.
                var add = completed.FirstOrDefault(a => a.Transition.Operation == ItemCollectionTransitionOperation.Add && a.Element == insertedElement);
                Verify.IsNotNull(add, "An Add transition completed for the inserted element.");
                var transition = add.Transition;
                var element = add.Element;
                Verify.IsTrue((transition.Triggers & ItemCollectionTransitionTriggers.CollectionChangeAdd) != 0);
                Verify.IsFalse(transition.HasStarted, "A transition that was not animated was never started.");
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.ItemCollectionTransition", SharedHelpers.GetNativeRuntimeClassName(transition));
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.ItemCollectionTransitionCompletedEventArgs", SharedHelpers.GetNativeRuntimeClassName(add));

                var progress = transition.Start();
                Verify.IsTrue(transition.HasStarted);
                Verify.AreSame(transition, progress.Transition);
                Verify.AreSame(element, progress.Element);
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.ItemCollectionTransitionProgress", SharedHelpers.GetNativeRuntimeClassName(progress));
                int countBeforeComplete = completed.Count;
                progress.Complete();
                Verify.AreEqual(countBeforeComplete + 1, completed.Count, "Complete() raises TransitionCompleted synchronously.");
                Verify.AreSame(transition, completed.Last().Transition);

                provider.TransitionCompleted -= onCompleted;
                int countAfterRemoval = completed.Count;
                progress.Complete();
                Verify.AreEqual(countAfterRemoval, completed.Count, "A removed TransitionCompleted handler is not called.");
                Content = null;
            });
        }

        // Scenario: two repeaters use the same transition provider one after the other. The first one is released while the
        //           provider lives on, then an item is removed from the second one.
        // Expected: TransitionCompleted for the removed item only reaches the second repeater, which clears the element.
        // A failure means: the provider calls into the released repeater, which reads freed memory and usually crashes.
        [TestMethod]
        [TestProperty("Description", "Verifies that a shared ItemCollectionTransitionProvider does not call into an ItemsRepeater that was released.")]
        public void VerifySharedProviderDoesNotCallReleasedRepeater()
        {
            ItemCollectionTransitionProviderDerived provider = null;
            WeakReference releasedRepeater = null;
            ItemsRepeater repeater = null;
            UIElement removedElement = null;
            var data = new ObservableCollection<string>(Enumerable.Range(0, 3).Select(i => "Item #" + i));
            var removeCompletedEvent = new AutoResetEvent(false);
            bool animationsEnabled = false;

            RunOnUIThread.Execute(() =>
            {
                animationsEnabled = new global::Windows.UI.ViewManagement.UISettings().AnimationsEnabled;
                provider = new ItemCollectionTransitionProviderDerived() { ShouldAnimateFunc = (transition) => transition.Operation == ItemCollectionTransitionOperation.Remove };
            });

            if (!animationsEnabled)
            {
                Log.Warning("Skipping test: remove transitions are only queued when system animations are on.");
                return;
            }

            RunOnUIThread.Execute(() => { releasedRepeater = ShowRepeaterWithProvider(provider); });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { Content = null; });

            for (int i = 0; i < 10 && releasedRepeater.IsAlive; i++)
            {
                IdleSynchronizer.Wait();
                GC.Collect();
                GC.WaitForPendingFinalizers();
            }
            IdleSynchronizer.Wait();
            Verify.IsFalse(releasedRepeater.IsAlive, "Precondition: the first repeater was released.");

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater()
                {
                    ItemsSource = data,
                    ItemTransitionProvider = provider,
                    ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                };
                Content = repeater;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                removedElement = repeater.TryGetElement(0);
                provider.TransitionCompleted += (sender, args) =>
                {
                    if (args.Transition.Operation == ItemCollectionTransitionOperation.Remove)
                    {
                        removeCompletedEvent.Set();
                    }
                };
                data.RemoveAt(0);
            });

            Verify.IsTrue(removeCompletedEvent.WaitOne(DefaultWaitTimeInMS), "TransitionCompleted was raised for the removed item.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, repeater.GetElementIndex(removedElement), "The second repeater cleared the removed element.");
                Content = null;
            });
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private WeakReference ShowRepeaterWithProvider(ItemCollectionTransitionProvider provider)
        {
            var repeater = new ItemsRepeater()
            {
                ItemsSource = Enumerable.Range(0, 3).Select(i => "Item #" + i).ToList(),
                ItemTransitionProvider = provider,
                ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
            };
            Content = repeater;
            return new WeakReference(repeater);
        }

        // Scenario: take a real Add transition reported by the transition provider of an ItemsRepeater and queue it on a
        //           second, unattached provider with QueueTransition - first declining to animate it, then accepting.
        // Expected: nothing is raised synchronously; on the next frame the second provider raises TransitionCompleted for
        //           that same transition and element; StartTransitions receives it only when the provider wants to animate
        //           it and system animations are on (it is never asked otherwise).
        // A failure means: custom transition providers that queue their own transitions never see them start or complete.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemCollectionTransitionProvider.QueueTransition schedules StartTransitions and TransitionCompleted on the next frame.")]
        public void VerifyQueueTransitionSchedulesTransitionsOnNextFrame()
        {
            ItemsRepeater repeater = null;
            ItemCollectionTransitionProviderDerived repeaterProvider = null;
            ItemCollectionTransitionProviderDerived queueingProvider = null;
            var data = new ObservableCollection<string>(Enumerable.Range(0, 3).Select(i => "Item #" + i));
            var repeaterCompletedEvent = new AutoResetEvent(false);
            var queuedCompletedEvent = new AutoResetEvent(false);
            var queuedCompleted = new List<ItemCollectionTransitionCompletedEventArgs>();
            var shouldAnimateCalls = new List<ItemCollectionTransition>();
            var startedTransitions = new List<ItemCollectionTransition>();
            UIElement insertedElement = null;
            ItemCollectionTransition transition = null;
            bool animationsEnabled = false;

            RunOnUIThread.Execute(() =>
            {
                animationsEnabled = new global::Windows.UI.ViewManagement.UISettings().AnimationsEnabled;
                Log.Comment("System animations enabled: " + animationsEnabled);
                repeaterProvider = new ItemCollectionTransitionProviderDerived() { ShouldAnimateFunc = (t) => false };
                repeaterProvider.TransitionCompleted += (sender, args) =>
                {
                    if (insertedElement != null && args.Element == insertedElement && transition == null)
                    {
                        transition = args.Transition;
                        repeaterCompletedEvent.Set();
                    }
                };
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    ItemTransitionProvider = repeaterProvider,
                    ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                };
                Content = repeater;
                Content.UpdateLayout();
                data.Insert(0, "New");
                Content.UpdateLayout();
                insertedElement = repeater.TryGetElement(0);
                Verify.IsNotNull(insertedElement);
            });

            bool repeaterCompleted = repeaterCompletedEvent.WaitOne(DefaultWaitTimeInMS);
            Log.Comment("The repeater's Add transition completed: " + repeaterCompleted);
            Verify.IsTrue(repeaterCompleted, "The repeater's Add transition did not complete within " + DefaultWaitTimeInMS + "ms.");
            IdleSynchronizer.Wait();

            for (int pass = 0; pass < 2; pass++)
            {
                bool wantsAnimation = pass == 1;
                RunOnUIThread.Execute(() =>
                {
                    if (queueingProvider == null)
                    {
                        queueingProvider = new ItemCollectionTransitionProviderDerived();
                        queueingProvider.TransitionCompleted += (sender, args) =>
                        {
                            queuedCompleted.Add(args);
                            queuedCompletedEvent.Set();
                        };
                    }
                    queueingProvider.ShouldAnimateFunc = (t) => { shouldAnimateCalls.Add(t); return wantsAnimation; };
                    // The transitions are deliberately not started, so the provider completes them itself.
                    queueingProvider.StartTransitionsFunc = (transitions) => startedTransitions.AddRange(transitions);
                    queuedCompleted.Clear();
                    shouldAnimateCalls.Clear();
                    startedTransitions.Clear();

                    queueingProvider.QueueTransition(transition);

                    Verify.AreEqual(0, queuedCompleted.Count, "TransitionCompleted is not raised synchronously by QueueTransition.");
                    Verify.AreEqual(0, startedTransitions.Count, "StartTransitions is not called synchronously by QueueTransition.");
                });

                bool queuedTransitionCompleted = queuedCompletedEvent.WaitOne(DefaultWaitTimeInMS);
                Log.Comment("Queued transition completed (pass " + pass + "): " + queuedTransitionCompleted);
                Verify.IsTrue(queuedTransitionCompleted, "QueueTransition did not lead to TransitionCompleted within " + DefaultWaitTimeInMS + "ms (pass " + pass + ").");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, queuedCompleted.Count, "One TransitionCompleted for the queued transition.");
                    Verify.AreSame(transition, queuedCompleted[0].Transition);
                    Verify.AreSame(insertedElement, queuedCompleted[0].Element);
                    Verify.IsFalse(transition.HasStarted, "The queued transition was not started.");
                    // ShouldAnimateCore is only consulted when system animations are on.
                    Verify.AreEqual(animationsEnabled ? 1 : 0, shouldAnimateCalls.Count, "ShouldAnimateCore calls");
                    Verify.IsTrue(shouldAnimateCalls.All(t => t == transition));
                    if (wantsAnimation && animationsEnabled)
                    {
                        Verify.AreEqual(1, startedTransitions.Count, "StartTransitions receives the transition to animate.");
                        Verify.AreSame(transition, startedTransitions[0]);
                    }
                    else
                    {
                        Verify.AreEqual(0, startedTransitions.Count, "StartTransitions is not called when nothing is animated.");
                    }
                });
            }

            RunOnUIThread.Execute(() => { Content = null; });
        }

        // Scenario: remove an item from an ItemsRepeater whose LinedFlowLayout stretches its lines, so some items stay in
        //           their line while sliding and growing. A LinedFlowLayoutItemCollectionTransitionProvider subclass inspects
        //           the item visuals right after the base StartTransitions call.
        // Expected: when each same-line Move starts, its element shows its old size (a growing element is clipped back to it),
        //           and each clip is gone when TransitionCompleted is raised for its element.
        // A failure means: items snap to their new size and overlap their neighbors while sliding, or keep a stale clip.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayoutItemCollectionTransitionProvider clips growing same-line items back to their old size and removes the clip when the transition completes.")]
        public void VerifyLinedFlowLayoutMoveClipsGrowingItems()
        {
            VerifyLinedFlowLayoutMoveClips("<Border Background='Red'/>", expectGrowingItems: true);
        }

        // Scenario: same as VerifyLinedFlowLayoutMoveClipsGrowingItems, with 40px wide items whose layout slots grow while the
        //           items themselves keep their size.
        // Expected: no Move clips its element.
        // A failure means: the clip is sized from the layout slot and hides part of an item that did not grow.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayoutItemCollectionTransitionProvider does not clip items whose layout slot grows but whose rendered size does not.")]
        public void VerifyLinedFlowLayoutMoveDoesNotClipFixedWidthItems()
        {
            VerifyLinedFlowLayoutMoveClips("<Border Background='Red' Width='40' HorizontalAlignment='Left'/>", expectGrowingItems: false);
        }

        // Scenario: same as VerifyLinedFlowLayoutMoveClipsGrowingItems, with a 10px margin around every item, so each layout
        //           slot is 20px wider and taller than its item.
        // Expected: when each same-line Move starts, its element shows its old size.
        // A failure means: items with margins snap to their new size while sliding, or are clipped by the wrong amount.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayoutItemCollectionTransitionProvider clips growing same-line items that have margins back to their old size.")]
        public void VerifyLinedFlowLayoutMoveClipsGrowingItemsWithMargins()
        {
            VerifyLinedFlowLayoutMoveClips("<Border Background='Red' Margin='10'/>", expectGrowingItems: true);
        }

        // Scenario: same as VerifyLinedFlowLayoutMoveClipsGrowingItems, with 100px tall items and a 10px top and bottom margin
        //           in 100px lines, so every item overflows its line height, which does not change.
        // Expected: when each same-line Move starts, its element shows its old size; its height is not clipped.
        // A failure means: the clip crops the height of items that overflow a line whose height did not change.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayoutItemCollectionTransitionProvider does not clip the height of growing same-line items that overflow their unchanged line height.")]
        public void VerifyLinedFlowLayoutMoveDoesNotClipOverflowingHeight()
        {
            VerifyLinedFlowLayoutMoveClips("<Border Background='Red' Height='100' Margin='0,10' VerticalAlignment='Bottom'/>", expectGrowingItems: true);
        }

        private void VerifyLinedFlowLayoutMoveClips(string itemXaml, bool expectGrowingItems)
        {
            ItemsRepeater repeater = null;
            var aspectRatios = new ObservableCollection<double>(Enumerable.Range(0, 40).Select(i => 0.6 + (i * 37 % 13) / 10.0));
            var pending = new HashSet<ItemCollectionTransition>();
            var clippedElements = new HashSet<UIElement>();
            var oldSizes = new Dictionary<UIElement, Size>();
            var failures = new List<string>();
            var completedEvent = new AutoResetEvent(false);
            bool recording = false;
            bool animationsEnabled = false;
            int grownCount = 0;
            int slotGrownCount = 0;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    animationsEnabled = new global::Windows.UI.ViewManagement.UISettings().AnimationsEnabled;
                    Log.Comment("System animations enabled: " + animationsEnabled);

                    var layout = new LinedFlowLayout() { LineHeight = 100, LineSpacing = 8, MinItemSpacing = 8, ItemsStretch = LinedFlowLayoutItemsStretch.Fill };
                    layout.ItemsInfoRequested += (sender, args) =>
                    {
                        args.ItemsRangeStartIndex = 0;
                        args.SetDesiredAspectRatios(aspectRatios.ToArray());
                    };

                    var provider = new LinedFlowLayoutItemCollectionTransitionProviderDerived();
                    provider.AfterStartTransitions = (transitions) =>
                    {
                        if (!recording)
                        {
                            return;
                        }

                        foreach (var transition in transitions.Where(t => t.HasStarted))
                        {
                            pending.Add(transition);

                            if (transition.Operation != ItemCollectionTransitionOperation.Move)
                            {
                                continue;
                            }

                            var element = (FrameworkElement)transition.Start().Element;
                            var clip = Microsoft.UI.Xaml.Hosting.ElementCompositionPreview.GetElementVisual(element).Clip;
                            var oldBounds = transition.OldBounds;
                            var newBounds = transition.NewBounds;

                            if (clip != null)
                            {
                                clippedElements.Add(element);
                            }

                            if (Math.Abs(oldBounds.Y - newBounds.Y) >= 0.001)
                            {
                                continue;
                            }

                            if (newBounds.Width - oldBounds.Width > 0.5)
                            {
                                slotGrownCount++;
                            }

                            if (!oldSizes.TryGetValue(element, out var oldSize))
                            {
                                failures.Add($"The Move from {oldBounds} to {newBounds} is for an element that was not realized before the change.");
                                continue;
                            }

                            if (element.ActualWidth > oldSize.Width + 1)
                            {
                                grownCount++;
                            }

                            // The element is already at its new size; a clip may only hide what it grew by. Layout rounding
                            // can shift the old size by up to a pixel.
                            var insetClip = clip as Microsoft.UI.Composition.InsetClip;
                            double visibleWidth = element.ActualWidth - (insetClip?.RightInset ?? 0.0f);
                            double visibleHeight = element.ActualHeight - (insetClip?.BottomInset ?? 0.0f);

                            if (Math.Abs(visibleWidth - Math.Min(oldSize.Width, element.ActualWidth)) > 1 ||
                                Math.Abs(visibleHeight - Math.Min(oldSize.Height, element.ActualHeight)) > 1)
                            {
                                failures.Add($"The Move from {oldBounds} to {newBounds} starts at {visibleWidth}x{visibleHeight} instead of its old size {oldSize.Width}x{oldSize.Height} (now {element.ActualWidth}x{element.ActualHeight}).");
                            }
                        }
                    };
                    provider.TransitionCompleted += (sender, args) =>
                    {
                        if (!pending.Remove(args.Transition))
                        {
                            return;
                        }

                        if (clippedElements.Contains(args.Element) &&
                            Microsoft.UI.Xaml.Hosting.ElementCompositionPreview.GetElementVisual(args.Element).Clip != null)
                        {
                            failures.Add($"The clip is still set when the Move to {args.Transition.NewBounds} completes.");
                        }

                        if (pending.Count == 0)
                        {
                            completedEvent.Set();
                        }
                    };

                    repeater = new ItemsRepeater()
                    {
                        Layout = layout,
                        ItemsSource = aspectRatios,
                        ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + itemXaml + "</DataTemplate>"),
                        ItemTransitionProvider = provider,
                        Width = 1000,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    Content = repeater;
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                if (!animationsEnabled)
                {
                    Log.Warning("System animations are off, so StartTransitions is never called and there is nothing to verify.");
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    for (int i = 0; i < Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChildrenCount(repeater); i++)
                    {
                        var element = (FrameworkElement)Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChild(repeater, i);
                        oldSizes[element] = new Size(element.ActualWidth, element.ActualHeight);
                    }

                    recording = true;
                    aspectRatios.RemoveAt(1);
                });

                Verify.IsTrue(completedEvent.WaitOne(DefaultWaitTimeInMS), "Every started transition completed within " + DefaultWaitTimeInMS + "ms.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"Same-line Moves whose slot grew: {slotGrownCount}, whose element grew: {grownCount}, elements clipped: {clippedElements.Count}");
                    Verify.IsGreaterThan(slotGrownCount, 0, "Removing the item makes at least one layout slot grow within its line.");
                    Verify.AreEqual(expectGrowingItems, grownCount > 0, "Same-line Moves whose element grew");

                    if (!expectGrowingItems)
                    {
                        Verify.AreEqual(0, clippedElements.Count, "No Move clips an element that did not grow.");
                    }

                    foreach (var failure in failures)
                    {
                        Log.Error(failure);
                    }

                    Verify.AreEqual(0, failures.Count);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (repeater != null)
                    {
                        // Stops LinedFlowLayout's measure timer before the next test starts.
                        repeater.Layout = null;
                    }

                    Content = null;
                });
            }
        }

        // Scenario: with a LinedFlowLayoutItemCollectionTransitionProvider on an ItemsRepeater, clear the collection and add
        //           new items in the same UI tick, so one transition batch holds Remove transitions caused by the Reset and
        //           Add transitions for the new items.
        // Expected: the Add transitions are started (animated) while the Remove transitions of the Reset are not
        //           started; the provider still reports TransitionCompleted for every removed element, those elements are
        //           recycled, and the repeater shows the new items.
        // A failure means: after a Reset the old items would animate out on top of the new items animating in.
        [TestMethod]
        [TestProperty("Description", "Verifies LinedFlowLayoutItemCollectionTransitionProvider skips Reset remove animations when the same batch has add animations, and still completes the removals.")]
        public void VerifyLinedFlowLayoutProviderSkipsRemoveAnimationsOnResetWithAdds()
        {
            ItemsRepeater repeater = null;
            var data = new ObservableCollection<string>(Enumerable.Range(0, 4).Select(i => "Old #" + i));
            var batches = new List<List<Tuple<ItemCollectionTransitionOperation, ItemCollectionTransitionTriggers, bool, UIElement>>>();
            var completedRemoves = new List<Tuple<UIElement, bool>>();
            var allRemovesCompleted = new ManualResetEvent(false);
            List<UIElement> oldElements = null;
            bool recording = false;
            bool animationsEnabled = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    // There is no test hook to force animations on for this path: ItemCollectionTransitionProvider reads
                    // SharedHelpers::IsAnimationsEnabled(), which is UISettings.AnimationsEnabled. The only animation
                    // override hook, ScrollPresenterTestHooks.IsAnimationsEnabledOverride, is consulted by ScrollPresenter
                    // alone. Like the other tests in this class, the animated expectations need system animations on.
                    animationsEnabled = new global::Windows.UI.ViewManagement.UISettings().AnimationsEnabled;
                    Log.Comment("System animations enabled: " + animationsEnabled);

                    var provider = new LinedFlowLayoutItemCollectionTransitionProviderDerived();
                    provider.AfterStartTransitions = (transitions) =>
                    {
                        if (recording)
                        {
                            batches.Add(transitions.Select(t => Tuple.Create(t.Operation, t.Triggers, t.HasStarted, t.HasStarted ? t.Start().Element : null)).ToList());
                        }
                    };
                    provider.TransitionCompleted += (sender, args) =>
                    {
                        if (recording && oldElements != null && args.Transition.Operation == ItemCollectionTransitionOperation.Remove && oldElements.Contains(args.Element))
                        {
                            completedRemoves.Add(Tuple.Create(args.Element, args.Transition.HasStarted));
                            if (completedRemoves.Select(c => c.Item1).Distinct().Count() == oldElements.Count)
                            {
                                allRemovesCompleted.Set();
                            }
                        }
                    };

                    repeater = new ItemsRepeater() {
                        ItemsSource = data,
                        ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                        ItemTransitionProvider = provider,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    Content = repeater;
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                if (!animationsEnabled)
                {
                    Log.Warning("System animations are off, so StartTransitions is never called and there is nothing to verify.");
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    oldElements = Enumerable.Range(0, 4).Select(i => repeater.TryGetElement(i)).ToList();
                    Verify.IsTrue(oldElements.All(e => e != null), "The four old items are realized.");
                    recording = true;
                    data.Clear();
                    for (int i = 0; i < 3; i++)
                    {
                        data.Add("New #" + i);
                    }

                    // Prepare the new elements now so that their Add transitions join the Remove transitions' batch.
                    Content.UpdateLayout();
                });

                Verify.IsTrue(allRemovesCompleted.WaitOne(DefaultWaitTimeInMS), "TransitionCompleted is raised for every removed element.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    foreach (var batch in batches)
                    {
                        Log.Comment("Batch: " + string.Join("; ", batch.Select(t => $"{t.Item1} {t.Item2} started={t.Item3}")));
                    }

                    var resetBatch = batches.FirstOrDefault(b => b.Any(t => t.Item1 == ItemCollectionTransitionOperation.Remove));
                    Verify.IsNotNull(resetBatch, "A batch holds the Remove transitions.");
                    var removes = resetBatch.Where(t => t.Item1 == ItemCollectionTransitionOperation.Remove).ToList();
                    var adds = resetBatch.Where(t => t.Item1 == ItemCollectionTransitionOperation.Add).ToList();
                    // A container can be prepared and cleared again within the same layout pass, which adds one Add and
                    // one Remove to the batch. So the counts are lower bounds, tied together by the net change in
                    // realized containers: 4 old items replaced by 3 new ones.
                    Verify.IsGreaterThanOrEqual(removes.Count, 4, "At least one Remove transition per old item.");
                    Verify.IsGreaterThanOrEqual(adds.Count, 3, "The same batch holds at least one Add transition per new item.");
                    Verify.AreEqual(3 - 4, adds.Count - removes.Count, "Adds minus Removes equals the change in realized containers.");
                    foreach (var remove in removes)
                    {
                        Verify.IsTrue((remove.Item2 & ItemCollectionTransitionTriggers.CollectionChangeReset) != 0, "The removal comes from the Reset.");
                        Verify.IsFalse(remove.Item3, "Reset removals are not animated when items are added in the same batch.");
                    }
                    foreach (var add in adds)
                    {
                        Verify.IsTrue(add.Item3, "Add transitions are animated.");
                        Verify.IsFalse(oldElements.Contains(add.Item4), "An added element is not one of the removed elements.");
                    }
                    var animatedAddElements = adds.Select(a => a.Item4).ToList();

                    Verify.AreEqual(4, completedRemoves.Select(c => c.Item1).Distinct().Count());
                    Verify.IsTrue(completedRemoves.All(c => !c.Item2), "The removals complete without having started.");
                    foreach (var oldElement in oldElements)
                    {
                        Verify.AreEqual(-1, repeater.GetElementIndex(oldElement), "A removed element no longer represents an item.");
                    }
                    for (int i = 0; i < 3; i++)
                    {
                        var element = repeater.TryGetElement(i) as TextBlock;
                        Verify.IsNotNull(element);
                        Verify.AreEqual("New #" + i, element.Text);
                        Verify.IsTrue(animatedAddElements.Contains(element), $"The element of new item {i} was animated in by an Add transition of the reset batch.");
                    }
                    Verify.IsNull(repeater.TryGetElement(3), "Only three items remain.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    recording = false;
                    Content = null;
                });
            }
        }

        struct CallInfo
        {
            public CallInfo(int index, ItemCollectionTransition transition)
            {
                Index = index;
                Transition = transition;
            }

            public int Index { get; set; }
            public ItemCollectionTransition Transition { get; set; }

            public override string ToString()
            {
                return $"Index: {Index} Operation: {Transition.Operation} Triggers: {Transition.Triggers} OldBounds: {Transition.OldBounds} NewBounds {Transition.NewBounds}";
            }
        };
    }

    // Calls the built-in LinedFlowLayout transitions, then lets the test inspect the item visuals they changed.
    internal partial class LinedFlowLayoutItemCollectionTransitionProviderDerived : LinedFlowLayoutItemCollectionTransitionProvider
    {
        public Action<IList<ItemCollectionTransition>> AfterStartTransitions { get; set; }

        protected override void StartTransitions(IList<ItemCollectionTransition> transitions)
        {
            base.StartTransitions(transitions);
            AfterStartTransitions?.Invoke(transitions);
        }
    }
}
