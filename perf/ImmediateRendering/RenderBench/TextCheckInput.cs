// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Windows.Foundation;

namespace RenderBench;

// Real-input stages of the lazy TextBlock layout check: OS-injected (SendInput) mouse moves over released text layouts,
// a real click + Japanese IME composition in a TextBox, and file handshakes so the runner can drive UIA (what Narrator
// reads) and a real display-scale change while the app waits.
static partial class TextCheck
{
    // Makes every TextBlock arrange again so the lazy path releases any layout rebuilt by an earlier hit-test.
    static async Task RearmAsync(Page page, Func<int, Task> frames)
    {
        foreach (var text in page.Texts)
        {
            text.InvalidateArrange();
        }
        await frames(3);
    }

    static async Task RealInputStagesAsync(ISceneHost host, Page page, Func<string, Task> capture, List<string> log, Func<int, Task> frames)
    {
        nint hwnd = host.Hwnd;
        Native.SetWindowPos(hwnd, -1, 0, 0, 0, 0, Native.SWP_NOMOVE | Native.SWP_NOSIZE);
        log.Add(FormattableString.Invariant(
            $"screen={Native.GetSystemMetrics(78)}x{Native.GetSystemMetrics(79)} scale={page.Root.XamlRoot.RasterizationScale}"));

        var enteredTexts = new HashSet<int>();
        for (int i = 0; i < page.Texts.Count; i++)
        {
            int index = i;
            page.Texts[i].PointerEntered += (_, _) => enteredTexts.Add(index);
        }
        var enteredControls = new HashSet<string>();
        foreach (var control in page.Hoverables)
        {
            control.PointerEntered += (s, _) => enteredControls.Add(s.GetType().Name);
        }

        // Hyperlink target: computed now (this hit-test rebuilds that layout), released again by the re-arm below.
        var linkText = page.Texts.First(t => t.Inlines.OfType<Hyperlink>().Any());
        var link = linkText.Inlines.OfType<Hyperlink>().First();
        var first = link.ContentStart.GetPositionAtOffset(1, LogicalDirection.Forward).GetCharacterRect(LogicalDirection.Forward);
        var linkPoint = ToScreen(hwnd, linkText, new Point(first.X + first.Width * 4, first.Y + first.Height / 2));
        var away = ToScreen(hwnd, page.Root, new Point(2, 2));

        await RearmAsync(page, frames);
        await MoveToAsync(away, 1);
        await capture("14-rearm");

        await MoveToAsync(linkPoint, 12);
        await capture("15-mouse-link");
        log.Add(FormattableString.Invariant($"mouse link at {linkPoint.X:F0},{linkPoint.Y:F0} entered link TextBlock={enteredTexts.Contains(page.Texts.IndexOf(linkText))}"));

        // Sweep the cursor across every TextBlock (real pointer moves hit-test each released layout).
        foreach (var text in page.Texts)
        {
            double y = text.ActualHeight / 2;
            await MoveToAsync(ToScreen(hwnd, text, new Point(4, y)), 2);
            await MoveToAsync(ToScreen(hwnd, text, new Point(text.ActualWidth - 4, y)), 6);
        }
        await MoveToAsync(away, 4);
        await capture("16-mouse-sweep");
        log.Add($"sweep entered {enteredTexts.Count}/{page.Texts.Count} TextBlocks");

        await RearmAsync(page, frames);
        await capture("17-rearranged");

        foreach (var control in page.Hoverables)
        {
            await MoveToAsync(ToScreen(hwnd, control, new Point(control.ActualWidth / 2, control.ActualHeight / 2)), 8);
            await Task.Delay(250);
        }
        await capture("18-mouse-buttons");
        log.Add($"entered controls: {string.Join(",", enteredControls.Order())}");
        await MoveToAsync(away, 6);
        await capture("19-mouse-away");

        await ImeStagesAsync(hwnd, page, capture, log);
        Native.SetWindowPos(hwnd, -2, 0, 0, 0, 0, Native.SWP_NOMOVE | Native.SWP_NOSIZE);
    }

    static async Task ImeStagesAsync(nint hwnd, Page page, Func<string, Task> capture, List<string> log)
    {
        var box = page.ImeBox;
        var center = ToScreen(hwnd, box, new Point(box.ActualWidth / 2, box.ActualHeight - 12));
        await MoveToAsync(center, 6);
        Native.Mouse(0x0002);
        Native.Mouse(0x0004);
        await Task.Delay(500);
        nint previous = Native.GetKeyboardLayout(0);
        nint japanese = Native.LoadKeyboardLayout("00000411", 1);
        Native.ActivateKeyboardLayout(japanese, 0);
        int tsf = Native.ActivateJapaneseImeProfile();
        await Task.Delay(500);
        Native.Key(0x16); // VK_IME_ON
        await Task.Delay(200);
        // Hiragana input mode through IMM (maps onto the TSF IME's open/conversion compartments).
        nint focus = Native.GetFocus();
        nint imc = Native.ImmGetContext(focus);
        Native.ImmSetOpenStatus(imc, true);
        Native.ImmSetConversionStatus(imc, 0x1 | 0x8, 0); // IME_CMODE_NATIVE | IME_CMODE_FULLSHAPE
        bool open = Native.ImmGetOpenStatus(imc);
        Native.ImmReleaseContext(focus, imc);
        if (Environment.GetEnvironmentVariable("RENDERBENCH_TEXTCHECK_IMEKEY") is { Length: > 0 } toggle)
        {
            Native.Key(Convert.ToUInt16(toggle, 16));
        }
        await Task.Delay(400);
        log.Add($"ime focus={box.FocusState} layout=0x{(long)Native.GetKeyboardLayout(0):X} imc={(imc != 0)} open={open} tsfActivate=0x{tsf:X8}");
        await capture("20-ime-focus");

        foreach (char c in "NIHONGO")
        {
            Native.Key(c);
            await Task.Delay(80);
        }
        await capture("21-ime-compose");
        Native.Key(0x20);
        await capture("22-ime-convert");
        Native.Key(0x0D);
        await capture("23-ime-commit");
        log.Add($"ime text='{box.Text}'");

        Native.Key(0x1A); // VK_IME_OFF
        Native.ActivateKeyboardLayout(previous, 0);
        page.Hoverables[0].Focus(FocusState.Programmatic);
        await Task.Delay(300);
    }

    // Waits for <dir>\<name>.done, which the runner writes after it finished acting on <dir>\<name>.ready.
    static async Task<bool> HandshakeAsync(string dir, string name, int timeoutSeconds)
    {
        File.WriteAllText(Path.Combine(dir, name + ".ready"), "");
        var clock = System.Diagnostics.Stopwatch.StartNew();
        string done = Path.Combine(dir, name + ".done");
        while (!File.Exists(done))
        {
            if (clock.Elapsed.TotalSeconds > timeoutSeconds)
            {
                return false;
            }
            await Task.Delay(200);
        }
        return true;
    }

    // Real display-scale change by the runner: dpi.ready -> runner changes the scale (or writes dpi.skip) -> capture ->
    // dpi-restore.ready -> runner restores the scale -> capture.
    static async Task RealDpiStagesAsync(string dir, Page page, Func<string, Task> capture, List<string> log)
    {
        double before = page.Root.XamlRoot.RasterizationScale;
        File.WriteAllText(Path.Combine(dir, "dpi.ready"), "");
        var clock = System.Diagnostics.Stopwatch.StartNew();
        while (page.Root.XamlRoot.RasterizationScale == before && !File.Exists(Path.Combine(dir, "dpi.skip")) && clock.Elapsed.TotalSeconds < 60)
        {
            await Task.Delay(200);
        }
        double changed = page.Root.XamlRoot.RasterizationScale;
        log.Add(FormattableString.Invariant($"realdpi {before} -> {changed}"));
        if (changed == before)
        {
            return;
        }
        await Task.Delay(1500);
        await capture("26-realdpi-changed");
        File.WriteAllText(Path.Combine(dir, "dpi-restore.ready"), "");
        clock.Restart();
        while (page.Root.XamlRoot.RasterizationScale != before && clock.Elapsed.TotalSeconds < 60)
        {
            await Task.Delay(200);
        }
        await Task.Delay(1500);
        log.Add(FormattableString.Invariant($"realdpi restored {page.Root.XamlRoot.RasterizationScale}"));
        await capture("27-realdpi-restored");
    }

    static Point ToScreen(nint hwnd, UIElement element, Point local)
    {
        var p = element.TransformToVisual(null).TransformPoint(local);
        double scale = element.XamlRoot.RasterizationScale;
        var origin = new Native.POINT();
        Native.ClientToScreen(hwnd, ref origin);
        return new Point(origin.X + p.X * scale, origin.Y + p.Y * scale);
    }

    static async Task MoveToAsync(Point target, int steps)
    {
        Native.GetCursorPos(out var start);
        for (int i = 1; i <= steps; i++)
        {
            Native.MoveAbsolute(start.X + (target.X - start.X) * i / steps, start.Y + (target.Y - start.Y) * i / steps);
            await Task.Delay(16);
        }
        await Task.Delay(60);
    }

    static class Native
    {
        public const uint SWP_NOMOVE = 0x2, SWP_NOSIZE = 0x1;

        [StructLayout(LayoutKind.Sequential)]
        public struct POINT { public int X, Y; }

        [StructLayout(LayoutKind.Explicit, Size = 40)]
        struct INPUT
        {
            [FieldOffset(0)] public uint Type;
            [FieldOffset(8)] public int Dx;
            [FieldOffset(12)] public int Dy;
            [FieldOffset(16)] public uint MouseData;
            [FieldOffset(20)] public uint MouseFlags;
            // Keyboard view of the same union.
            [FieldOffset(8)] public ushort Vk;
            [FieldOffset(10)] public ushort Scan;
            [FieldOffset(12)] public uint KeyFlags;
        }

        [DllImport("user32.dll")] static extern uint SendInput(uint count, INPUT[] inputs, int size);
        [DllImport("user32.dll")] public static extern int GetSystemMetrics(int index);
        [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT point);
        [DllImport("user32.dll")] public static extern bool ClientToScreen(nint hwnd, ref POINT point);
        [DllImport("user32.dll")] public static extern bool SetWindowPos(nint hwnd, nint after, int x, int y, int cx, int cy, uint flags);
        [DllImport("user32.dll")] public static extern nint GetKeyboardLayout(uint thread);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern nint LoadKeyboardLayout(string id, uint flags);
        [DllImport("user32.dll")] public static extern nint ActivateKeyboardLayout(nint hkl, uint flags);
        [DllImport("user32.dll")] public static extern nint GetFocus();
        [DllImport("imm32.dll")] public static extern nint ImmGetContext(nint hwnd);
        [DllImport("imm32.dll")] public static extern bool ImmReleaseContext(nint hwnd, nint imc);
        [DllImport("imm32.dll")] public static extern bool ImmSetOpenStatus(nint imc, bool open);
        [DllImport("imm32.dll")] public static extern bool ImmGetOpenStatus(nint imc);
        [DllImport("imm32.dll")] public static extern bool ImmSetConversionStatus(nint imc, uint conversion, uint sentence);

        [ComImport, Guid("71c6e74c-0f28-11d8-a82a-00065b84435c"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface ITfInputProcessorProfileMgr
        {
            [PreserveSig]
            int ActivateProfile(uint profileType, ushort langId, ref Guid clsid, ref Guid profile, nint hkl, uint flags);
        }

        // Microsoft Japanese IME TIP (in-box): activates it for this process so TSF text stores (TextBox) get IME input.
        public static int ActivateJapaneseImeProfile()
        {
            try
            {
                var manager = (ITfInputProcessorProfileMgr)Activator.CreateInstance(
                    Type.GetTypeFromCLSID(new Guid("33C53A50-F456-4884-B049-85FD643ECFED"))!)!;
                var clsid = new Guid("03B5835F-F03C-411B-9CE2-AA23E1171E36");
                var profile = new Guid("A76C93D9-5523-4E90-AAFA-4DB112F9AC76");
                // TF_PROFILETYPE_INPUTPROCESSOR, TF_IPPMF_FORPROCESS | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE
                return manager.ActivateProfile(1, 0x411, ref clsid, ref profile, 0, 0x10000000 | 0x4);
            }
            catch (Exception e)
            {
                return e.HResult;
            }
        }

        public static void MoveAbsolute(double x, double y)
        {
            int vx = GetSystemMetrics(76), vy = GetSystemMetrics(77), vw = GetSystemMetrics(78), vh = GetSystemMetrics(79);
            var input = new INPUT
            {
                Type = 0,
                Dx = (int)Math.Round((x - vx) * 65535.0 / (vw - 1)),
                Dy = (int)Math.Round((y - vy) * 65535.0 / (vh - 1)),
                MouseFlags = 0x0001 | 0x8000 | 0x4000, // MOVE | ABSOLUTE | VIRTUALDESK
            };
            SendInput(1, [input], Marshal.SizeOf<INPUT>());
        }

        public static void Mouse(uint flags) =>
            SendInput(1, [new INPUT { Type = 0, MouseFlags = flags }], Marshal.SizeOf<INPUT>());

        public static void Key(ushort vk)
        {
            ushort scan = (ushort)MapVirtualKey(vk, 0);
            SendInput(2, [new INPUT { Type = 1, Vk = vk, Scan = scan }, new INPUT { Type = 1, Vk = vk, Scan = scan, KeyFlags = 0x2 }], Marshal.SizeOf<INPUT>());
        }

        [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint mapType);
    }
}
