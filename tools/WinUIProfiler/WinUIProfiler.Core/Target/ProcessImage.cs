// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using Microsoft.Win32.SafeHandles;

namespace WinUIProfiler.Engine.Target;

// The executable of a running process. Unlike Process.MainModule, this needs no administrator rights for a process that
// has them.
[SupportedOSPlatform("windows")]
internal static class ProcessImage
{
    private const uint QueryLimitedInformation = 0x1000;
    private const int ErrorInvalidParameter = 87;
    private const int MaxPath = 32768;

    // False when the process has closed. Path is null when Windows doesn't tell it, as for another user's process.
    public static bool TryGetPath(int processId, out string? path)
    {
        path = null;
        using var process = OpenProcess(QueryLimitedInformation, false, processId);
        if (process.IsInvalid)
        {
            return Marshal.GetLastPInvokeError() != ErrorInvalidParameter;
        }

        var text = new char[MaxPath];
        var length = text.Length;
        if (QueryFullProcessImageName(process, 0, text, ref length))
        {
            path = new(text, 0, length);
        }

        return true;
    }

    [DllImport("kernel32.dll", ExactSpelling = true, SetLastError = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern SafeProcessHandle OpenProcess(uint access, [MarshalAs(UnmanagedType.Bool)] bool inherit, int processId);

    [DllImport("kernel32.dll", EntryPoint = "QueryFullProcessImageNameW", CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool QueryFullProcessImageName(SafeProcessHandle process, uint flags, [Out] char[] path, ref int length);
}
