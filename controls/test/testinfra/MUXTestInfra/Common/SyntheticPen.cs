// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.ComponentModel;
using System.Drawing;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Windows.Apps.Test.Foundation;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common
{
    // The legacy input wrapper supports complete pen gestures, but not pen hover
    // or interleaving an independent pointer while the pen is down.
    public sealed class SyntheticPen : IDisposable
    {
        private const uint PenType = 3;
        private const uint InRange = 0x2;
        private const uint InContact = 0x4;
        private const uint FirstButton = 0x10;
        private const uint SecondButton = 0x20;
        private const uint BarrelFlag = 0x1;
        private const uint Down = 0x10000;
        private const uint Update = 0x20000;
        private const uint Up = 0x40000;
        private IntPtr device;
        private Point position;
        private bool pressed;
        private uint penFlags;
        private readonly object injectionLock = new object();
        private readonly UIObject inputReport;
        private readonly Timer contactTimer;
        private uint contactFlags;

        // With waitForApp, every step waits until the XAML app has raised the pointer event for it, which Wait.ForIdle doesn't
        // do, and a pressed pen stays pressed: Windows lifts a contact that isn't reported for about half a second, so the
        // contact is reported again until the test releases it. InkCanvas takes pen input off the UI thread, so its tests
        // wait for its own events instead.
        public SyntheticPen(bool waitForApp = false)
        {
            device = CreateSyntheticPointerDevice(PenType, 1, 3 /* POINTER_FEEDBACK_NONE */);
            if (device == IntPtr.Zero)
            {
                throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateSyntheticPointerDevice(PT_PEN)");
            }
            if (waitForApp)
            {
                inputReport = FindElement.ById("__PenInputReceived");
                contactTimer = new Timer(_ => ReportContact(), null, 100, 100);
            }
        }

        public void Hover(Point point)
        {
            if (pressed) { throw new InvalidOperationException("Release the pen before hovering."); }
            Inject(point, InRange | Update, "Moved");
        }

        public void Press(Point point)
        {
            if (pressed) { throw new InvalidOperationException("The pen is already pressed."); }
            Inject(point, InRange | InContact | FirstButton | Down, "Pressed");
        }

        // Contact with the barrel button held: a secondary (non-primary) pen press.
        public void PressBarrel(Point point)
        {
            if (pressed) { throw new InvalidOperationException("The pen is already pressed."); }
            penFlags = BarrelFlag;
            Inject(point, InRange | InContact | SecondButton | Down, "Pressed");
        }

        public void Move(Point point)
        {
            if (!pressed) { throw new InvalidOperationException("Press the pen before moving in contact."); }
            Inject(point, InRange | InContact | FirstButton | Update, "Moved");
        }

        public void Release()
        {
            if (pressed)
            {
                Inject(position, InRange | Up, "Released");
                penFlags = 0;
            }
        }

        public void LeaveRange()
        {
            if (pressed) { throw new InvalidOperationException("Release the pen before leaving range."); }
            Inject(position, Update, "Exited");
        }

        private void Inject(Point point, uint flags, string expectedEvent)
        {
            string before = inputReport?.GetText();
            bool isDrag = pressed && point != position;
            lock (injectionLock)
            {
                InjectFrame(point, flags);
                position = point;
                pressed = (flags & InContact) != 0;
                contactFlags = pressed ? (flags & ~Down) | Update : 0;
            }
            if (inputReport != null)
            {
                // A pressed pen keeps raising PointerMoved where it is, so a drag has arrived only when the position changes.
                // A hovering pen doesn't, and it can start where the pen of the test before was, so there the count matters.
                bool hasArrived(string text) => expectedEvent == "Moved" && isDrag
                    ? GetPosition(text) != GetPosition(before)
                    : GetCount(text, expectedEvent) > GetCount(before, expectedEvent);
                string after = Wait.ForText(inputReport, hasArrived, $"the app to raise Pointer{expectedEvent} for the pen");
                if (!hasArrived(after))
                {
                    // Without the input, a check that nothing has happened would pass without testing anything.
                    throw new TimeoutException($"The app didn't raise Pointer{expectedEvent} for the pen at {point}. Its last report is '{after}'.");
                }
            }
            Wait.ForIdle();
        }

        private void ReportContact()
        {
            lock (injectionLock)
            {
                if (device != IntPtr.Zero && contactFlags != 0)
                {
                    try
                    {
                        InjectFrame(position, contactFlags);
                    }
                    catch (Win32Exception e)
                    {
                        contactFlags = 0;
                        Log.Comment($"Reporting the pen contact again failed: {e.Message}");
                    }
                }
            }
        }

        // The test app reports, for example, "Pressed=1;Moved=3;Released=1;Exited=0;X=100;Y=200".
        private static int GetCount(string report, string name)
        {
            string value = report.Split(';').FirstOrDefault(part => part.StartsWith(name + "="));
            return value == null ? 0 : int.Parse(value.Substring(name.Length + 1));
        }

        private static (int, int) GetPosition(string report) => (GetCount(report, "X"), GetCount(report, "Y"));

        private void InjectFrame(Point point, uint flags)
        {
            if (device == IntPtr.Zero) { throw new ObjectDisposedException(nameof(SyntheticPen)); }
            var input = new PointerTypeInfo
            {
                Type = PenType,
                Info = new PointerUnion
                {
                    Pen = new PenInfo
                    {
                        Pointer = new PointerInfo
                        {
                            Type = PenType,
                            Id = 1,
                            Flags = flags,
                            PixelLocation = point
                        },
                        Flags = penFlags,
                        Mask = 1 /* PEN_MASK_PRESSURE */,
                        Pressure = (flags & InContact) != 0 ? 512u : 0u
                    }
                }
            };
            if (!InjectSyntheticPointerInput(device, new[] { input }, 1))
            {
                throw new Win32Exception(Marshal.GetLastWin32Error(), $"InjectSyntheticPointerInput flags=0x{flags:x}");
            }
        }

        // Best effort: never throws, so a failure inside the test isn't masked by cleanup.
        public void Dispose()
        {
            if (device != IntPtr.Zero)
            {
                try
                {
                    Release();
                }
                catch (Exception e)
                {
                    pressed = false;
                    Log.Comment($"Releasing the synthetic pen during cleanup failed: {e.Message}");
                }
                contactTimer?.Dispose();
                lock (injectionLock)
                {
                    DestroySyntheticPointerDevice(device);
                    device = IntPtr.Zero;
                }
            }
        }

        [DllImport("user32.dll", SetLastError = true)]
        private static extern IntPtr CreateSyntheticPointerDevice(uint type, uint maxCount, uint feedback);

        [DllImport("user32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool InjectSyntheticPointerInput(IntPtr device, [In] PointerTypeInfo[] input, uint count);

        [DllImport("user32.dll")]
        private static extern void DestroySyntheticPointerDevice(IntPtr device);

        // Native winuser.h layout. The union includes touch solely to preserve its
        // native size/alignment for both 32-bit and 64-bit test hosts.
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
