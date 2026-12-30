// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;

// Records a real trace file of the test process: the events of its own providers and of its .NET runtime. A session that
// runs in the process it records needs no administrator rights, but has no kernel events.
internal static class PrivateTrace
{
    private const int NameLength = 1024;

    // Keywords 0 are all of the provider's events.
    internal static void Record(string path, (Guid Provider, ulong Keywords)[] providers, Action body) =>
        Record(path, providers, _ => body());

    // The body gets the session, for WriteClassic.
    internal static void Record(string path, (Guid Provider, ulong Keywords)[] providers, Action<ulong> body)
    {
        var headerSize = Marshal.SizeOf<EventTraceProperties>();
        var size = headerSize + 2 * NameLength * sizeof(char);
        var memory = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.Copy(new byte[size], 0, memory, size);
            Marshal.StructureToPtr(new EventTraceProperties
            {
                BufferSize = size,
                SessionId = Guid.NewGuid(),
                ClockType = 1, // QPC
                Flags = 0x20000, // WNODE_FLAG_TRACED_GUID
                TraceBufferKilobytes = 64,
                LogFileMode = 0x20801, // Sequential file, private, in this process
                LoggerNameOffset = headerSize,
                LogFileNameOffset = headerSize + NameLength * sizeof(char)
            }, memory, false);
            Marshal.Copy(path.ToCharArray(), 0, memory + headerSize + NameLength * sizeof(char), path.Length);
            Check(StartTraceW(out var session, $"WinUIProfiler-Tests-{Guid.NewGuid():N}", memory));
            try
            {
                foreach (var (provider, keywords) in providers)
                {
                    Check(EnableTraceEx2(session, provider, 1, 5, keywords, 0, 0, 0));
                }

                body(session);
            }
            finally
            {
                Check(ControlTraceW(session, null, memory, 1));
            }
        }
        finally
        {
            Marshal.FreeHGlobal(memory);
        }
    }

    // Writes a TraceLogging event without fields.
    internal static void Write(Guid provider, string providerName, string eventName)
    {
        var traits = Metadata([.. Encoding.UTF8.GetBytes(providerName), 0]);
        var metadata = Metadata([0, .. Encoding.UTF8.GetBytes(eventName), 0]);
        GCHandle traitsHandle = GCHandle.Alloc(traits, GCHandleType.Pinned), metadataHandle = GCHandle.Alloc(metadata, GCHandleType.Pinned);
        Check(EventRegister(provider, 0, 0, out var registration));
        try
        {
            Check(EventWriteTransfer(registration, new(Channel: 11, Level: 4), 0, 0, 2,
                [new(traitsHandle.AddrOfPinnedObject(), traits.Length, 2), new(metadataHandle.AddrOfPinnedObject(), metadata.Length, 1)]));
        }
        finally
        {
            Check(EventUnregister(registration));
            metadataHandle.Free();
            traitsHandle.Free();
        }
    }

    // Writes an event as Windows itself does, which has the GUID and number of its kind instead of a provider.
    internal static void WriteClassic(ulong session, Guid kind, byte type, byte[] data)
    {
        const int HeaderSize = 48, TracedGuid = 0x20000;
        var content = new byte[HeaderSize + data.Length];
        // EVENT_TRACE_HEADER: the size, the type at 4, the kind at 24 and the flags at 44. Windows sets the rest.
        BitConverter.GetBytes((ushort)content.Length).CopyTo(content, 0);
        content[4] = type;
        kind.ToByteArray().CopyTo(content, 24);
        BitConverter.GetBytes(TracedGuid).CopyTo(content, 44);
        data.CopyTo(content, HeaderSize);
        Check(TraceEvent(session, content));
    }

    private static byte[] Metadata(byte[] content) => [.. BitConverter.GetBytes((ushort)(content.Length + sizeof(ushort))), .. content];

    private static void Check(int error)
    {
        if (error != 0) throw new Win32Exception(error);
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct EventTraceProperties
    {
        public int BufferSize, ProviderId;
        public long HistoricalContext, TimeStamp;
        public Guid SessionId;
        public int ClockType, Flags;
        public int TraceBufferKilobytes, MinimumBuffers, MaximumBuffers, MaximumFileSize, LogFileMode, FlushTimer, EnableFlags, AgeLimit;
        public int NumberOfBuffers, FreeBuffers, EventsLost, BuffersWritten, LogBuffersLost, RealTimeBuffersLost;
        public nint LoggerThreadId;
        public int LogFileNameOffset, LoggerNameOffset;
    }

    private readonly record struct EventDescriptor(ushort Id = 0, byte Version = 0, byte Channel = 0, byte Level = 0, byte Opcode = 0,
        ushort Task = 0, ulong Keyword = 0);

    private readonly record struct EventDataDescriptor(long Pointer, int Size, int Type);

    [DllImport("advapi32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int StartTraceW(out ulong session, string name, nint properties);

    [DllImport("advapi32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int ControlTraceW(ulong session, string? name, nint properties, int control);

    [DllImport("advapi32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int EnableTraceEx2(ulong session, in Guid provider, int control, byte level, ulong anyKeywords,
        ulong allKeywords, int timeout, nint parameters);

    [DllImport("advapi32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int TraceEvent(ulong session, byte[] eventAndHeader);

    [DllImport("advapi32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int EventRegister(in Guid provider, nint callback, nint context, out long registration);

    [DllImport("advapi32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int EventUnregister(long registration);

    [DllImport("advapi32.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern int EventWriteTransfer(long registration, in EventDescriptor descriptor, nint activity, nint related,
        int count, EventDataDescriptor[] data);
}
