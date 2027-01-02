// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace WinUIProfiler.Engine.Ingestion;

// Reads another process's memory without making its working set larger: only pages that are in it now. A page can still leave between
// the check and the read, and then the read brings it back.
internal static unsafe class ResidentMemory
{
    internal const uint Access = 0x10 | 0x400; // PROCESS_VM_READ and, for the check, PROCESS_QUERY_INFORMATION
    private const int Page = 4096, Part = 256;

    // False if any page is outside the working set or can't be read.
    internal static bool Read(SafeProcessHandle process, ulong address, Span<byte> buffer)
    {
        var pages = stackalloc PageState[Part];
        while (!buffer.IsEmpty)
        {
            var first = address & ~(ulong)(Page - 1);
            var bytes = (int)Math.Min((ulong)buffer.Length, Part * (ulong)Page - (address - first));
            var count = (int)((address - first + (ulong)bytes + Page - 1) / Page);
            for (var i = 0; i < count; i++) pages[i] = new() { Address = (nuint)(first + (ulong)i * Page) };
            if (!K32QueryWorkingSetEx(process, pages, (uint)(count * sizeof(PageState)))) return false;
            for (var i = 0; i < count; i++)
                if ((pages[i].Attributes & 1) == 0) return false;
            fixed (byte* data = buffer)
            {
                if (!ReadProcessMemory(process, (nuint)address, data, (nuint)bytes, out var read) || read != (nuint)bytes) return false;
            }

            address += (ulong)bytes;
            buffer = buffer[bytes..];
        }

        return true;
    }

    // PSAPI_WORKING_SET_EX_INFORMATION
    [StructLayout(LayoutKind.Sequential)]
    private struct PageState
    {
        internal nuint Address, Attributes;
    }

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool K32QueryWorkingSetEx(SafeProcessHandle process, PageState* pages, uint bytes);

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool ReadProcessMemory(SafeProcessHandle process, nuint address, void* buffer, nuint size, out nuint read);
}
