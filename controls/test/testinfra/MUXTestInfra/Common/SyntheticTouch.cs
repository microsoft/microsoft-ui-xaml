// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common
{
    // The legacy input wrapper supports whole touch gestures only. This injects separate
    // press/hold/move/release steps and can keep two contacts down at once.
    public sealed class SyntheticTouch : IDisposable
    {
        private const uint TouchType = 2;
        private const uint InRange = 0x2;
        private const uint InContact = 0x4;
        private const uint Primary = 0x2000;
        private const uint Down = 0x10000;
        private const uint Update = 0x20000;
        private const uint Up = 0x40000;
        private const int ErrorInvalidParameter = 87;
        private static readonly TimeSpan ConditionTimeout = TimeSpan.FromSeconds(20);
        private readonly Point?[] contacts;
        private IntPtr device;

        public SyntheticTouch(int maxContacts = 2)
        {
            contacts = new Point?[maxContacts];
            device = CreateSyntheticPointerDevice(TouchType, (uint)maxContacts, 3 /* POINTER_FEEDBACK_NONE */);
            if (device == IntPtr.Zero)
            {
                throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateSyntheticPointerDevice(PT_TOUCH)");
            }
        }

        // Windows lifts a contact that isn't reported for about half a second. To keep it for longer, don't wait for idle,
        // and call Hold or HoldUntil instead.
        public void Press(int contact, Point point, bool waitForIdle = true)
        {
            if (contacts[contact].HasValue) { throw new InvalidOperationException("The contact is already down."); }
            contacts[contact] = point;
            try
            {
                InjectFrame(contact, InRange | InContact | Down);
            }
            catch
            {
                contacts[contact] = null;
                throw;
            }
            if (waitForIdle)
            {
                Wait.ForIdle();
            }
        }

        // Like Press, but returns false when the OS rejects the frame as invalid. Older Windows
        // builds reject a second simultaneous synthetic touch contact with ERROR_INVALID_PARAMETER.
        public bool TryPress(int contact, Point point)
        {
            try
            {
                Press(contact, point);
                return true;
            }
            catch (Win32Exception e) when (e.NativeErrorCode == ErrorInvalidParameter)
            {
                Log.Comment($"Synthetic touch contact {contact} was rejected: {e.Message}");
                return false;
            }
        }

        public void Move(int contact, Point point)
        {
            if (!contacts[contact].HasValue) { throw new InvalidOperationException("Press the contact before moving it."); }
            contacts[contact] = point;
            InjectFrame(contact, InRange | InContact | Update);
        }

        // Keeps every contact still, re-reporting it so the system does not time it out.
        public void Hold(int milliseconds)
        {
            for (int elapsed = 0; elapsed < milliseconds; elapsed += 50)
            {
                InjectFrame(-1, 0);
                Thread.Sleep(50);
            }
        }

        // Keeps every contact still until the condition is true.
        public void HoldUntil(Func<bool> condition, string description)
        {
            ReportUntil(condition, description, 10, () => InjectFrame(-1, 0));
        }

        // Moves the contact back and forth between two points until the condition is true.
        public void MoveUntil(int contact, Point first, Point second, Func<bool> condition, string description)
        {
            bool isAtFirst = false;
            ReportUntil(condition, description, 20, () =>
            {
                isAtFirst = !isAtFirst;
                Move(contact, isAtFirst ? first : second);
            });
        }

        // The condition is checked on another thread, so that a slow answer from the app doesn't interrupt the reports.
        private static void ReportUntil(Func<bool> condition, string description, int interval, Action report)
        {
            bool isAbandoned = false;
            Task check = Task.Run(() =>
            {
                while (!Volatile.Read(ref isAbandoned) && !condition())
                {
                    Thread.Sleep(20);
                }
            });
            var clock = Stopwatch.StartNew();
            try
            {
                while (!check.Wait(interval))
                {
                    if (clock.Elapsed > ConditionTimeout)
                    {
                        throw new TimeoutException($"Timed out waiting for {description} while the touch contact was held.");
                    }
                    report();
                }
            }
            finally
            {
                Volatile.Write(ref isAbandoned, true);
            }
        }

        public void Release(int contact)
        {
            if (contacts[contact].HasValue)
            {
                try
                {
                    InjectFrame(contact, Up);
                }
                finally
                {
                    contacts[contact] = null;
                }
                Wait.ForIdle();
            }
        }

        // Every frame reports all contacts that are down; only 'contact' changes state.
        private void InjectFrame(int contact, uint flags)
        {
            if (device == IntPtr.Zero) { throw new ObjectDisposedException(nameof(SyntheticTouch)); }
            var frame = Enumerable.Range(0, contacts.Length)
                .Where(i => contacts[i].HasValue)
                .Select(i => new PointerTypeInfo
                {
                    Type = TouchType,
                    Info = new PointerUnion
                    {
                        Touch = new TouchInfo
                        {
                            Pointer = new PointerInfo
                            {
                                Type = TouchType,
                                Id = (uint)i,
                                Flags = (i == contact ? flags : InRange | InContact | Update) | (i == 0 ? Primary : 0),
                                PixelLocation = contacts[i].Value
                            }
                        }
                    }
                })
                .ToArray();
            if (frame.Length > 0 && !InjectSyntheticPointerInput(device, frame, (uint)frame.Length))
            {
                throw new Win32Exception(Marshal.GetLastWin32Error(), $"InjectSyntheticPointerInput contact={contact} flags=0x{flags:x}");
            }
        }

        // Best effort: never throws, so a failure inside the test isn't masked by cleanup.
        // Destroying the device lifts any contact that couldn't be released.
        public void Dispose()
        {
            if (device != IntPtr.Zero)
            {
                for (int i = 0; i < contacts.Length; ++i)
                {
                    try
                    {
                        Release(i);
                    }
                    catch (Exception e)
                    {
                        Log.Comment($"Releasing synthetic touch contact {i} during cleanup failed: {e.Message}");
                    }
                }
                DestroySyntheticPointerDevice(device);
                device = IntPtr.Zero;
            }
        }

        [DllImport("user32.dll", SetLastError = true)]
        private static extern IntPtr CreateSyntheticPointerDevice(uint type, uint maxCount, uint feedback);

        [DllImport("user32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool InjectSyntheticPointerInput(IntPtr device, [In] PointerTypeInfo[] input, uint count);

        [DllImport("user32.dll")]
        private static extern void DestroySyntheticPointerDevice(IntPtr device);

        // Native winuser.h layout; the pen member keeps the union's native size.
        [StructLayout(LayoutKind.Sequential)]
        private struct PointerTypeInfo { public uint Type; public PointerUnion Info; }

        [StructLayout(LayoutKind.Explicit)]
        private struct PointerUnion
        {
            [FieldOffset(0)] public PenInfo Pen;
            [FieldOffset(0)] public TouchInfo Touch;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct PointerInfo
        {
            public uint Type, Id, FrameId, Flags;
            public IntPtr SourceDevice, Target;
            public Point PixelLocation, HimetricLocation, PixelLocationRaw, HimetricLocationRaw;
            public uint Time, HistoryCount;
            public int InputData;
            public uint KeyStates;
            public ulong PerformanceCount;
            public uint ButtonChangeType;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct PenInfo
        {
            public PointerInfo Pointer;
            public uint Flags, Mask, Pressure, Rotation;
            public int TiltX, TiltY;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct TouchInfo
        {
            public PointerInfo Pointer;
            public uint Flags, Mask;
            public int Left, Top, Right, Bottom, RawLeft, RawTop, RawRight, RawBottom;
            public uint Orientation, Pressure;
        }
    }
}
