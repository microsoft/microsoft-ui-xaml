using System.Diagnostics;
using System.Runtime.InteropServices;

namespace RenderBench;

// Per-thread CPU split for W1/W2: enumerates this process's threads (NtGetNextThread), reads GetThreadTimes, and classifies
// each thread once by the module containing its Win32 start address (ThreadCategories.Classify).
sealed unsafe class ThreadCpuSampler
{
    const uint THREAD_QUERY_INFORMATION = 0x40;
    const int ThreadQuerySetWin32StartAddress = 9;
    const uint GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS = 0x4;
    const uint GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT = 0x2;

    static readonly string[] s_rasterModules = ["d3d10warp.dll", "d2d1.dll", "dwrite.dll", "d3d11.dll", "dxgi.dll", "gdiplus.dll"];

    readonly ThreadCpuAccumulator _accumulator = new();
    readonly Dictionary<(int, long), string?> _startModules = [];

    // Must be called on the UI (dispatcher) thread.
    public void CaptureUiThread() => _accumulator.UiThreadId = (int)GetCurrentThreadId();

    public (double[] CategoryMs, int LiveThreads) Take()
    {
        lock (_startModules)
        {
            return _accumulator.Add(Snapshot());
        }
    }

    public IReadOnlyList<ThreadCpuAccumulator.ModuleSummary> Modules() => _accumulator.Modules();

    // Raster-stack modules loaded in this process with their file versions, for pinning WARP golden references.
    public static IEnumerable<(string Module, string Version)> RasterModuleVersions()
    {
        foreach (ProcessModule module in Process.GetCurrentProcess().Modules)
        {
            if (s_rasterModules.Contains(module.ModuleName, StringComparer.OrdinalIgnoreCase)
                || module.ModuleName.StartsWith("DWriteCore", StringComparison.OrdinalIgnoreCase))
            {
                yield return (module.ModuleName, module.FileVersionInfo.FileVersion ?? "");
            }
        }
    }

    List<ThreadCpuAccumulator.Observation> Snapshot()
    {
        // NtGetNextThread walks only this process's threads. Toolhelp32 snapshots every thread on the system, which cost
        // ~140 ms of CPU per second at the 2 Hz sample rate and inflated every CPU measurement.
        var result = new List<ThreadCpuAccumulator.Observation>();
        nint process = GetCurrentProcess();
        nint thread = 0;
        while (NtGetNextThread(process, thread, THREAD_QUERY_INFORMATION, 0, 0, out nint next) >= 0)
        {
            if (thread != 0)
            {
                CloseHandle(thread);
            }
            thread = next;
            if (!GetThreadTimes(thread, out long creation, out _, out long kernel, out long user))
            {
                continue;
            }
            int id = (int)GetThreadId(thread);
            var key = (id, creation);
            if (!_startModules.TryGetValue(key, out string? module))
            {
                module = StartModule(thread);
                _startModules[key] = module;
            }
            result.Add(new(id, creation, module, (kernel + user) / 10000.0));
        }
        if (thread != 0)
        {
            CloseHandle(thread);
        }
        return result;
    }

    static string? StartModule(nint thread)
    {
        nint start;
        if (NtQueryInformationThread(thread, ThreadQuerySetWin32StartAddress, &start, (uint)sizeof(nint), null) < 0 || start == 0)
        {
            return null;
        }
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, start, out nint module))
        {
            return null;
        }
        char* path = stackalloc char[1024];
        uint length = GetModuleFileNameW(module, path, 1024);
        return length == 0 ? null : new string(path, 0, (int)length);
    }

    [DllImport("ntdll.dll")]
    static extern int NtGetNextThread(nint process, nint thread, uint access, uint attributes, uint flags, out nint next);

    [DllImport("kernel32.dll")]
    static extern nint GetCurrentProcess();

    [DllImport("kernel32.dll")]
    static extern uint GetThreadId(nint thread);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool GetThreadTimes(nint thread, out long creation, out long exit, out long kernel, out long user);

    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(nint handle);

    [DllImport("kernel32.dll")]
    static extern uint GetCurrentThreadId();

    [DllImport("ntdll.dll")]
    static extern int NtQueryInformationThread(nint thread, int infoClass, void* info, uint length, uint* returnLength);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool GetModuleHandleExW(uint flags, nint address, out nint module);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern uint GetModuleFileNameW(nint module, char* path, uint size);
}
