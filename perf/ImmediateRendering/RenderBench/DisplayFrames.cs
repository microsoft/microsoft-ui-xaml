using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;

namespace RenderBench;

// Frames that actually reached the screen, without PresentMon or ETW. DWM counts every desktop composition (cFrame) and
// every vblank (cRefresh) in DwmGetCompositionTimingInfo. A background thread polls it every ~1 ms during the interaction
// and records the time of each new composition, so we get displayed frames/s, the gaps between displayed frames and the
// refreshes that showed no new frame. This works for every mode (lifted, system compositor, immediate), because
// everything on screen goes through DWM. It counts the whole desktop, so keep other windows still while measuring.
// Not valid when DWM is not composing the app (independent flip / fullscreen) or in a remote session, where vblanks
// are virtual (checked: measured vblank rate must match the monitor's refresh rate).
sealed unsafe class DisplayFrameSampler
{
    [DllImport("dwmapi.dll")] static extern int DwmGetCompositionTimingInfo(nint hwnd, byte* info);
    [DllImport("kernel32.dll")] static extern nint CreateWaitableTimerExW(nint attributes, char* name, uint flags, uint access);
    [DllImport("kernel32.dll")] static extern int SetWaitableTimer(nint timer, long* dueTime, int period, nint completion, nint arg, int resume);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(nint handle, uint milliseconds);
    [DllImport("kernel32.dll")] static extern int CloseHandle(nint handle);

    // sizeof(DWM_TIMING_INFO) with dwmapi.h's 1-byte packing; offsets below follow the same layout.
    const int TimingInfoSize = 292;

    readonly record struct Timing(ulong PeriodQpc, ulong Refreshes, ulong ComposeQpc, ulong Frames);

    static Timing? Read()
    {
        byte* info = stackalloc byte[TimingInfoSize];
        new Span<byte>(info, TimingInfoSize).Clear();
        *(uint*)info = TimingInfoSize;
        if (DwmGetCompositionTimingInfo(0, info) < 0)
        {
            return null;
        }
        return new Timing(PeriodQpc: *(ulong*)(info + 12), Refreshes: *(ulong*)(info + 36), ComposeQpc: *(ulong*)(info + 48), Frames: *(ulong*)(info + 56));
    }

    readonly List<double> _intervalsMs = new();
    Thread? _thread;
    volatile bool _stop;
    Timing _start;
    long _startTicks;
    ulong _lastFrame, _lastComposeQpc;
    long _unsampled;

    public bool Start()
    {
        Stop(0);
        if (Read() is not { } start)
        {
            return false;
        }
        _start = start;
        _lastFrame = start.Frames;
        _lastComposeQpc = start.ComposeQpc;
        _unsampled = 0;
        _intervalsMs.Clear();
        _startTicks = Stopwatch.GetTimestamp();
        _stop = false;
        _thread = new Thread(Run) { IsBackground = true, Priority = ThreadPriority.AboveNormal, Name = "DisplayFrames" };
        _thread.Start();
        return true;
    }

    void Run()
    {
        // High-resolution waitable timer: Thread.Sleep(1) can sleep 15.6 ms, longer than a 120 Hz frame.
        nint timer = CreateWaitableTimerExW(0, null, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, 0x1F0003 /* TIMER_ALL_ACCESS */);
        long due = -10000; // 1 ms, relative, in 100 ns units
        while (!_stop)
        {
            if (timer != 0 && SetWaitableTimer(timer, &due, 0, 0, 0, 0) != 0)
            {
                WaitForSingleObject(timer, 100);
            }
            else
            {
                Thread.Sleep(1);
            }
            if (Read() is not { } t || t.Frames == _lastFrame)
            {
                continue;
            }
            if (t.Frames - _lastFrame > 1)
            {
                // More than one composition since the last poll: their individual times are unknown.
                _unsampled += (long)(t.Frames - _lastFrame - 1);
            }
            else if (t.ComposeQpc > _lastComposeQpc && _lastComposeQpc != 0)
            {
                lock (_intervalsMs)
                {
                    _intervalsMs.Add((t.ComposeQpc - _lastComposeQpc) * 1000.0 / Stopwatch.Frequency);
                }
            }
            _lastFrame = t.Frames;
            _lastComposeQpc = t.ComposeQpc;
        }
        if (timer != 0)
        {
            CloseHandle(timer);
        }
    }

    // Stops sampling; returns the "interaction display ..." log line, or null when nothing was sampled.
    public string? Stop(double monitorHz)
    {
        if (_thread is null)
        {
            return null;
        }
        _stop = true;
        _thread.Join();
        _thread = null;
        if (monitorHz <= 0 || Read() is not { } end)
        {
            return null;
        }
        double seconds = Math.Max(Stopwatch.GetElapsedTime(_startTicks).TotalSeconds, 0.001);
        double frames = end.Frames - _start.Frames;
        double refreshes = end.Refreshes - _start.Refreshes;
        double vblankHz = refreshes / seconds;
        double periodMs = end.PeriodQpc > 0 ? end.PeriodQpc * 1000.0 / Stopwatch.Frequency : 1000 / monitorHz;
        double[] sorted;
        lock (_intervalsMs)
        {
            sorted = _intervalsMs.OrderBy(x => x).ToArray();
        }
        double P(double q) => sorted.Length == 0 ? 0 : sorted[Math.Min(sorted.Length - 1, (int)(q * sorted.Length))];
        // A gap of k refresh periods between displayed frames = k - 1 refreshes that showed no new frame.
        long skipped = sorted.Sum(x => Math.Max(0L, (long)Math.Round(x / periodMs) - 1));
        double smooth = sorted.Length == 0 ? 0 : 100.0 * sorted.Count(x => x < 1.5 * periodMs) / sorted.Length;
        bool valid = Math.Abs(vblankHz - monitorHz) <= 0.15 * monitorHz;
        return string.Create(CultureInfo.InvariantCulture,
            $"interaction display fps {frames / seconds:F1} frames {frames:F0} refreshes {refreshes:F0} vblankhz {vblankHz:F1} " +
            $"p50 {P(0.5):F2} p95 {P(0.95):F2} max {(sorted.Length == 0 ? 0 : sorted[^1]):F2} skipped {skipped} smooth {smooth:F1} " +
            $"unsampled {_unsampled} valid {(valid ? 1 : 0)}");
    }
}
