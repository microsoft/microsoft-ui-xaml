// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Concurrent;
using System.ComponentModel;
using System.Runtime.ExceptionServices;
using System.Runtime.InteropServices;
using System.Threading;

using Common;
using Microsoft.UI.Private.Controls;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
#if CSWINRT3_0
using NativeEventRegistrationToken = global::WindowsRuntime.InteropServices.EventRegistrationToken;
#else
using NativeNotifyPropertyChanged = global::ABI.System.ComponentModel.INotifyPropertyChangedMethods;
using NativePropertyChangedHandler = global::ABI.System.ComponentModel.PropertyChangedEventHandler;
using NativeEventRegistrationToken = global::WinRT.EventRegistrationToken;
#endif

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using ButtonInteractionInvokedHandler = global::System.EventHandler<ButtonInteraction, ButtonInteractionInvokedEventArgs>;
#else
    using ButtonInteractionInvokedHandler = global::Windows.Foundation.TypedEventHandler<ButtonInteraction, ButtonInteractionInvokedEventArgs>;
#endif

    [TestClass]
    public class ButtonInteractionCoverageTests : ApiTestBase
    {
        [TestMethod]
        public void NewDetachedInstancesHaveIndependentDefaults()
        {
            var states = CaptureIndependentStates();
            Verify.AreEqual(ButtonInteractionInvokeMode.Release, states[0].Mode, "First instance starts in Release mode.");
            Verify.AreEqual(ButtonInteractionInvokeMode.Release, states[1].Mode, "Second instance starts in Release mode.");
            Verify.IsFalse(states[0].Hovering, "First instance starts without a hover.");
            Verify.IsFalse(states[0].Pressing, "First instance starts without a press.");
            Verify.IsFalse(states[1].Hovering, "Second instance starts without a hover.");
            Verify.IsFalse(states[1].Pressing, "Second instance starts without a press.");
            VerifyState(states[2], ButtonInteractionInvokeMode.Hover, "First instance after its write");
            VerifyState(states[3], ButtonInteractionInvokeMode.Release, "Second instance after first's write");
            VerifyState(states[4], ButtonInteractionInvokeMode.Press, "Second instance after its write");
            VerifyState(states[5], ButtonInteractionInvokeMode.Hover, "First instance after second's write");
            VerifyState(states[6], ButtonInteractionInvokeMode.Release, "Instance created after both writes");
        }

        [TestMethod]
        public void DetachedInvokeModeTransitionsNotifyOnlyWhenChanged()
        {
            ObserveModeTransitions(out var changesAtIdle, out var invocationsAtIdle);
            Verify.AreEqual(6, changesAtIdle, "No additional PropertyChanged callbacks after draining the dispatcher.");
            Verify.AreEqual(0, invocationsAtIdle, "No invocation from detached mode changes.");
        }

        [TestMethod]
        public void PropertyChangedTracksSubscriptionsAndInstances()
        {
            ObserveSubscriptions(out var firstAtIdle, out var remainingAtIdle, out var peerAtIdle);
            Verify.AreEqual(3, firstAtIdle, "No deferred callbacks to the self-removing listener.");
            Verify.AreEqual(4, remainingAtIdle, "No deferred callbacks to the active subject listener after the peer write.");
            Verify.AreEqual(2, peerAtIdle, "No deferred callbacks to the peer listener.");
        }

        [TestMethod]
        public void NativePropertyChangedRemovalRevokesOnlyTheRequestedToken()
        {
            VerifyNativePropertyChangedRemoval(removeFirst: true);
            VerifyNativePropertyChangedRemoval(removeFirst: false);
        }

        private static unsafe void VerifyNativePropertyChangedRemoval(bool removeFirst)
        {
            var context = removeFirst ? "Removing the first registration: " : "Removing the second registration: ";
            int removedCount = 0;
            int retainedCount = 0;
            OnUIThread(() =>
            {
                var interaction = new ButtonInteraction();
#if CSWINRT3_0
                using var notifier = new OwnedComPointer(WindowsRuntimeTestHelpers.QueryNativeInterface(interaction, global::WindowsRuntime.InteropServices.WellKnownInterfaceIIDs.IID_Microsoft_UI_Xaml_Data_INotifyPropertyChanged));
                using var removedHandler = OwnedComPointer.ForHandler((_, _) => Interlocked.Increment(ref removedCount));
                using var retainedHandler = OwnedComPointer.ForHandler((_, _) => Interlocked.Increment(ref retainedCount));
#else
                using var notifier = ((global::WinRT.IWinRTObject)interaction).NativeObject.As(NativeNotifyPropertyChanged.IID);
                using var removedHandler = NativePropertyChangedHandler.CreateMarshaler((_, _) => Interlocked.Increment(ref removedCount));
                using var retainedHandler = NativePropertyChangedHandler.CreateMarshaler((_, _) => Interlocked.Increment(ref retainedCount));
#endif

                // The managed event wrapper clears its callback before revoking the native token.
                const int AddPropertyChangedSlot = 6; // First slot after IInspectable.
                const int RemovePropertyChangedSlot = 7;
                var source = notifier.ThisPtr;
                var vtable = *(IntPtr**)source;
                var add = (delegate* unmanaged[Stdcall]<IntPtr, IntPtr, NativeEventRegistrationToken*, int>)vtable[AddPropertyChangedSlot];
                var remove = (delegate* unmanaged[Stdcall]<IntPtr, NativeEventRegistrationToken, int>)vtable[RemovePropertyChangedSlot];

                var firstHandler = removeFirst ? removedHandler : retainedHandler;
                var secondHandler = removeFirst ? retainedHandler : removedHandler;
                NativeEventRegistrationToken firstToken;
                Marshal.ThrowExceptionForHR(add(source, firstHandler.ThisPtr, &firstToken));
                bool firstRevoked = false;
                try
                {
                    NativeEventRegistrationToken secondToken;
                    Marshal.ThrowExceptionForHR(add(source, secondHandler.ThisPtr, &secondToken));
                    bool secondRevoked = false;
                    try
                    {
                        interaction.InvokeMode = ButtonInteractionInvokeMode.Hover;
                        Verify.AreEqual(1, removedCount, context + "The token to be removed receives the initial notification.");
                        Verify.AreEqual(1, retainedCount, context + "The retained token receives the initial notification.");

                        Marshal.ThrowExceptionForHR(remove(source, removeFirst ? firstToken : secondToken));
                        firstRevoked = removeFirst;
                        secondRevoked = !removeFirst;
                        interaction.InvokeMode = ButtonInteractionInvokeMode.Press;
                        Verify.AreEqual(1, removedCount, context + "The removed token must not receive another callback.");
                        Verify.AreEqual(2, retainedCount, context + "The retained token still receives notifications.");
                    }
                    finally
                    {
                        if (!secondRevoked)
                        {
                            Marshal.ThrowExceptionForHR(remove(source, secondToken));
                        }
                    }
                }
                finally
                {
                    if (!firstRevoked)
                    {
                        Marshal.ThrowExceptionForHR(remove(source, firstToken));
                    }
                }
            });
            IdleSynchronizer.Wait();
            Verify.AreEqual(1, Volatile.Read(ref removedCount), context + "No deferred callback to the removed token.");
            Verify.AreEqual(2, Volatile.Read(ref retainedCount), context + "No duplicate deferred callback to the retained token.");
        }

#if CSWINRT3_0
        // An owned native pointer, shaped like the CsWinRT 2.x object references the test uses.
        private sealed unsafe class OwnedComPointer : IDisposable
        {
            // Microsoft.UI.Xaml.Data.PropertyChangedEventHandler; CsWinRT 3.0 doesn't expose this IID publicly.
            private static readonly Guid IID_PropertyChangedEventHandler = new Guid("E3DE52F6-1E32-5DA6-BB2D-B5B6096C962D");

            public OwnedComPointer(IntPtr pointer)
            {
                ThisPtr = pointer;
            }

            public IntPtr ThisPtr { get; private set; }

            public static OwnedComPointer ForHandler(PropertyChangedEventHandler handler)
            {
                return new OwnedComPointer((IntPtr)global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.ConvertToUnmanaged(
                    handler, IID_PropertyChangedEventHandler));
            }

            public void Dispose()
            {
                if (ThisPtr != IntPtr.Zero)
                {
                    Marshal.Release(ThisPtr);
                    ThisPtr = IntPtr.Zero;
                }
            }
        }
#endif

        private static InteractionState[] CaptureIndependentStates()
        {
            var states = new InteractionState[7];
            OnUIThread(() =>
            {
                var first = new ButtonInteraction();
                var second = new ButtonInteraction();

                states[0] = new InteractionState(first);
                states[1] = new InteractionState(second);

                first.InvokeMode = ButtonInteractionInvokeMode.Hover;
                states[2] = new InteractionState(first);
                states[3] = new InteractionState(second);

                second.InvokeMode = ButtonInteractionInvokeMode.Press;
                states[4] = new InteractionState(second);
                states[5] = new InteractionState(first);
                states[6] = new InteractionState(new ButtonInteraction());
            });
            return states;
        }

        private static void ObserveModeTransitions(out int changesAtIdle, out int invocationsAtIdle)
        {
            // Starting in Release, this sequence exercises each ordered pair of modes once.
            var steps = new[]
            {
                (ButtonInteractionInvokeMode.Release, false),
                (ButtonInteractionInvokeMode.Press, true),
                (ButtonInteractionInvokeMode.Press, false),
                (ButtonInteractionInvokeMode.Hover, true),
                (ButtonInteractionInvokeMode.Hover, false),
                (ButtonInteractionInvokeMode.Press, true),
                (ButtonInteractionInvokeMode.Release, true),
                (ButtonInteractionInvokeMode.Hover, true),
                (ButtonInteractionInvokeMode.Release, true),
            };
            ButtonInteraction interaction = null;
            ChangeLog changes = null;
            var invokedCount = 0;
            ButtonInteractionInvokedHandler invoked =
                (sender, args) => Interlocked.Increment(ref invokedCount);

            try
            {
                OnUIThread(() =>
                {
                    interaction = new ButtonInteraction();
                    changes = new ChangeLog(interaction);
                    changes.Attach();
                    interaction.Invoked += invoked;
                    VerifyState(interaction, ButtonInteractionInvokeMode.Release, "Matrix starting state");
                    Verify.AreEqual(0, changes.Count, "Subscription alone must not report a change.");

                    var previous = ButtonInteractionInvokeMode.Release;
                    var expectedCount = 0;
                    foreach (var (requested, expectNotification) in steps)
                    {
                        var step = previous + " -> " + requested;
                        interaction.InvokeMode = requested;
                        VerifyState(interaction, requested, step);
                        if (expectNotification)
                        {
                            changes.VerifyNotice(expectedCount++, requested, step);
                        }
                        Verify.AreEqual(expectedCount, changes.Count, step + ": PropertyChanged count at return.");
                        Verify.AreEqual(0, Volatile.Read(ref invokedCount), step + ": setting a mode is not input.");
                        previous = requested;
                    }
                });

                IdleSynchronizer.Wait();
                changesAtIdle = changes.Count;
                invocationsAtIdle = Volatile.Read(ref invokedCount);
            }
            finally
            {
                OnUIThread(() =>
                {
                    changes?.Detach();
                    if (interaction != null)
                    {
                        interaction.Invoked -= invoked;
                    }
                });
            }
        }

        private static void ObserveSubscriptions(out int firstAtIdle, out int remainingAtIdle, out int peerAtIdle)
        {
            ButtonInteraction subject = null;
            ButtonInteraction peer = null;
            ChangeLog first = null;
            ChangeLog remaining = null;
            ChangeLog peerLog = null;

            try
            {
                OnUIThread(() =>
                {
                    subject = new ButtonInteraction();
                    peer = new ButtonInteraction();
                    first = new ChangeLog(subject);
                    remaining = new ChangeLog(subject);
                    peerLog = new ChangeLog(peer);
                    first.Attach();
                    remaining.Attach();
                    peerLog.Attach();
                    Verify.AreEqual(0, first.Count, "Adding the first listener must not notify it.");
                    Verify.AreEqual(0, remaining.Count, "Adding a second listener must not notify it.");
                    Verify.AreEqual(0, peerLog.Count, "Adding a listener to the peer must not notify it.");

                    subject.InvokeMode = ButtonInteractionInvokeMode.Press;
                    VerifyState(subject, ButtonInteractionInvokeMode.Press, "Subject with two listeners");
                    VerifyState(peer, ButtonInteractionInvokeMode.Release, "Peer after subject write");
                    first.VerifyNotice(0, ButtonInteractionInvokeMode.Press, "First listener");
                    remaining.VerifyNotice(0, ButtonInteractionInvokeMode.Press, "Second listener");
                    Verify.AreEqual(1, first.Count, "First listener gets exactly one callback.");
                    Verify.AreEqual(1, remaining.Count, "Second listener gets exactly one callback.");
                    Verify.AreEqual(0, peerLog.Count, "Subject writes must not notify the peer.");

                    first.Detach();
                    VerifyState(subject, ButtonInteractionInvokeMode.Press, "Removing a listener must not change the mode");
                    subject.InvokeMode = ButtonInteractionInvokeMode.Hover;
                    VerifyState(subject, ButtonInteractionInvokeMode.Hover, "Subject after first listener removed");
                    remaining.VerifyNotice(1, ButtonInteractionInvokeMode.Hover, "Remaining listener");
                    Verify.AreEqual(1, first.Count, "Removed listener must stay quiet.");
                    Verify.AreEqual(2, remaining.Count, "Remaining listener gets exactly one more callback.");
                    Verify.AreEqual(0, peerLog.Count, "The peer remains quiet during the second subject write.");

                    remaining.Detach();
                    VerifyState(subject, ButtonInteractionInvokeMode.Hover, "Removing the last listener must preserve the mode");
                    subject.InvokeMode = ButtonInteractionInvokeMode.Press;
                    VerifyState(subject, ButtonInteractionInvokeMode.Press, "Subject without listeners");
                    Verify.AreEqual(1, first.Count, "First listener stays quiet with no subscriptions.");
                    Verify.AreEqual(2, remaining.Count, "Last removed listener stays quiet.");
                    Verify.AreEqual(0, peerLog.Count, "Removing all subject listeners must not notify the peer.");

                    first.Attach(detachOnNotice: true);
                    Verify.AreEqual(1, first.Count, "Reattachment must not replay earlier changes.");
                    VerifyState(subject, ButtonInteractionInvokeMode.Press, "Reattachment must preserve the nondefault mode");
                    subject.InvokeMode = ButtonInteractionInvokeMode.Press;
                    VerifyState(subject, ButtonInteractionInvokeMode.Press, "Subject after first write following reattachment");
                    Verify.AreEqual(1, first.Count, "The first write after reattachment is a no-op.");
                    subject.InvokeMode = ButtonInteractionInvokeMode.Hover;
                    first.VerifyNotice(1, ButtonInteractionInvokeMode.Hover, "Reattached listener");
                    VerifyState(subject, ButtonInteractionInvokeMode.Hover, "Subject after reattachment and change");
                    Verify.AreEqual(2, first.Count, "Reattached listener gets exactly one new callback.");
                    Verify.AreEqual(2, remaining.Count, "Reattaching the first handler does not revive the other.");
                    Verify.AreEqual(0, peerLog.Count, "The peer still has not changed or raised a notification.");

                    subject.InvokeMode = ButtonInteractionInvokeMode.Release;
                    VerifyState(subject, ButtonInteractionInvokeMode.Release, "Subject after the listener removed itself");
                    Verify.AreEqual(2, first.Count, "A listener that removes itself receives no subsequent callback.");
                    Verify.AreEqual(2, remaining.Count, "The other removed listener stays quiet.");
                    Verify.AreEqual(0, peerLog.Count, "The peer stays quiet during subject self-removal.");

                    VerifyState(peer, ButtonInteractionInvokeMode.Release, "Peer after subject subscription cycle");
                    peer.InvokeMode = ButtonInteractionInvokeMode.Press;
                    peerLog.VerifyNotice(0, ButtonInteractionInvokeMode.Press, "Peer after subject listener changes");
                    VerifyState(peer, ButtonInteractionInvokeMode.Press, "Peer after its own write");
                    VerifyState(subject, ButtonInteractionInvokeMode.Release, "Subject after peer write");
                    Verify.AreEqual(1, peerLog.Count, "Peer's subscription survives all subject changes.");
                    Verify.AreEqual(2, first.Count, "Peer write must not notify the subject.");
                    Verify.AreEqual(2, remaining.Count, "Peer write must not notify the removed listener.");
                });

                IdleSynchronizer.Wait();
                Verify.AreEqual(2, first.Count, "No deferred callbacks after sole-listener self-removal.");
                Verify.AreEqual(2, remaining.Count, "No deferred callbacks to the previously removed listener.");
                Verify.AreEqual(1, peerLog.Count, "No deferred callbacks after the original peer write.");

                OnUIThread(() =>
                {
                    first.Attach(detachOnNotice: true);
                    remaining.Attach();
                    Verify.AreEqual(2, first.Count, "Reattaching the self-remover must be quiet.");
                    Verify.AreEqual(2, remaining.Count, "Reattaching the other listener must be quiet.");

                    subject.InvokeMode = ButtonInteractionInvokeMode.Press;
                    VerifyState(subject, ButtonInteractionInvokeMode.Press, "Subject during two-listener self-removal");
                    // Each listener's log is checked independently; relative order is not part of the contract.
                    first.VerifyNotice(2, ButtonInteractionInvokeMode.Press, "Self-remover with another listener present");
                    remaining.VerifyNotice(2, ButtonInteractionInvokeMode.Press, "Survivor during self-removal");
                    Verify.AreEqual(3, first.Count, "The self-remover receives the current notification once.");
                    Verify.AreEqual(3, remaining.Count, "The survivor also receives the current notification once.");
                    Verify.AreEqual(1, peerLog.Count, "Self-removal during dispatch must not notify the peer.");

                    subject.InvokeMode = ButtonInteractionInvokeMode.Hover;
                    VerifyState(subject, ButtonInteractionInvokeMode.Hover, "Subject after a distinct follow-up change");
                    remaining.VerifyNotice(3, ButtonInteractionInvokeMode.Hover, "Survivor on the next change");
                    Verify.AreEqual(3, first.Count, "The self-remover is absent on the next change.");
                    Verify.AreEqual(4, remaining.Count, "The survivor receives the next notification once.");
                    Verify.AreEqual(1, peerLog.Count, "The follow-up subject write must not notify the peer.");
                    VerifyState(peer, ButtonInteractionInvokeMode.Press, "Peer before the isolation check");

                    // The last subject write confirmed that its surviving listener is active.
                    peer.InvokeMode = ButtonInteractionInvokeMode.Release;
                    peerLog.VerifyNotice(1, ButtonInteractionInvokeMode.Release, "Peer with an active subject listener");
                    VerifyState(peer, ButtonInteractionInvokeMode.Release, "Peer after the isolation check");
                    VerifyState(subject, ButtonInteractionInvokeMode.Hover, "Subject after the peer write");
                    Verify.AreEqual(2, peerLog.Count, "The peer gets exactly one new notification.");
                    Verify.AreEqual(4, remaining.Count, "The peer write must not notify the active subject listener.");
                    Verify.AreEqual(3, first.Count, "The peer write must not revive the subject's self-remover.");
                });

                IdleSynchronizer.Wait();
                OnUIThread(() =>
                {
                    VerifyState(subject, ButtonInteractionInvokeMode.Hover, "Subject after idle with its listener still active");
                    VerifyState(peer, ButtonInteractionInvokeMode.Release, "Peer after idle");
                });
                firstAtIdle = first.Count;
                remainingAtIdle = remaining.Count;
                peerAtIdle = peerLog.Count;
            }
            finally
            {
                OnUIThread(() =>
                {
                    first?.Detach();
                    remaining?.Detach();
                    peerLog?.Detach();
                });
            }
        }

        private static void VerifyState(ButtonInteraction interaction, ButtonInteractionInvokeMode mode, string step)
        {
            VerifyState(new InteractionState(interaction), mode, step);
        }

        private static void VerifyState(InteractionState state, ButtonInteractionInvokeMode mode, string step)
        {
            Verify.AreEqual(mode, state.Mode, step + ": current mode.");
            Verify.IsFalse(state.Hovering, step + ": detached interaction is not hovering.");
            Verify.IsFalse(state.Pressing, step + ": detached interaction is not pressing.");
        }

        private static void OnUIThread(Action action)
        {
            ExceptionDispatchInfo failure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception exception)
                {
                    // Report on the test thread instead of letting an exception escape the dispatcher.
                    failure = ExceptionDispatchInfo.Capture(exception);
                }
            });
            failure?.Throw();
        }

        private sealed class InteractionState
        {
            public InteractionState(ButtonInteraction interaction)
            {
                Mode = interaction.InvokeMode;
                Hovering = interaction.IsHovering;
                Pressing = interaction.IsPressing;
            }

            public ButtonInteractionInvokeMode Mode { get; }
            public bool Hovering { get; }
            public bool Pressing { get; }
        }

        private sealed class ChangeNotice
        {
            public ChangeNotice(bool correctSender, string property, InteractionState state)
            {
                CorrectSender = correctSender;
                Property = property;
                State = state;
            }

            public bool CorrectSender { get; }
            public string Property { get; }
            public InteractionState State { get; }
        }

        private sealed class ChangeLog
        {
            private readonly ButtonInteraction _owner;
            private readonly PropertyChangedEventHandler _handler;
            private readonly ConcurrentQueue<ChangeNotice> _notices = new();
            private bool _attached;
            private bool _detachOnNotice;

            public ChangeLog(ButtonInteraction owner)
            {
                _owner = owner;
                _handler = RecordChange;
            }

            public int Count => _notices.Count;

            public void Attach(bool detachOnNotice = false)
            {
                _detachOnNotice = detachOnNotice;
                _owner.PropertyChanged += _handler;
                _attached = true;
            }

            public void Detach()
            {
                if (_attached)
                {
                    _owner.PropertyChanged -= _handler;
                    _attached = false;
                }
            }

            private void RecordChange(object sender, PropertyChangedEventArgs args)
            {
                // A misrouted callback must not try to read XAML properties on the wrong thread.
                if (!IdleSynchronizer.DispatcherQueue.HasThreadAccess)
                {
                    _notices.Enqueue(new ChangeNotice(false, args?.PropertyName, null));
                    return;
                }

                _notices.Enqueue(new ChangeNotice(sender is ButtonInteraction projectedSender && projectedSender == _owner,
                    args?.PropertyName, new InteractionState(_owner)));
                if (_detachOnNotice)
                {
                    Detach();
                }
            }

            public void VerifyNotice(int index, ButtonInteractionInvokeMode mode, string step)
            {
                var notices = _notices.ToArray();
                Verify.IsGreaterThan(notices.Length, index, step + ": expected a synchronous callback.");
                if (notices.Length <= index)
                {
                    return;
                }

                var notice = notices[index];
                Verify.IsNotNull(notice.State, step + ": callback must run on the owning UI thread.");
                Verify.IsTrue(notice.CorrectSender, step + ": callback sender must be the interaction that changed.");
                Verify.AreEqual(nameof(ButtonInteraction.InvokeMode), notice.Property, step + ": notified property.");
                if (notice.State != null)
                {
                    VerifyState(notice.State, mode, step + " callback snapshot");
                }
            }
        }
    }
}
