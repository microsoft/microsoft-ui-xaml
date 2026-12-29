using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using WinUIProfiler.Contracts;

namespace WinUIProfiler.Engine.Ingestion;
// Mirrors WinUIProfiler.Native\Exports.h. Fixed-width fields and pack 8 apply on x64 and ARM64.
internal static class NativeMetricAbi
{
    internal const uint CpuVersion = 2;
    internal const uint CaptureVersion = 1;
    internal const uint MemoryVersion = 1;
    internal const uint GpuVersion = 1;
    internal const int MaxCpuGroups = 64;
    internal const int MaxLogicalProcessorsPerGroup = 64;
    internal const int MaxGpuRows = 256;
    internal const uint MaxGpuInstances = 4096;
    internal const uint Perf100nsTimer = 0x20510500;
    internal enum MetricStatus : uint
    {
        Ok,
        Warmup,
        Unavailable,
        Partial,
        CounterReset,
        TargetMissing,
        IdentityChanged
    }

    internal enum MetricSource : uint
    {
        NtGroupProcessTimesCompatibility = 2,
        ProcessMemoryEx2 = 4,
        ProcessMemoryEx = 5,
        EnglishPdhGpuEngine = 6,
        NtProcessSnapshotCpu = 9,
        NtProcessSnapshotMemory = 10
    }

    internal enum Clock : ulong
    {
        Boot100ns = 2,
        FileTime100ns = 3
    }

    internal enum ErrorDomain : uint
    {
        None,
        Win32,
        NtStatus
    }

    internal enum ByteUnit : uint
    {
        Bytes = 1
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct ProcessIdentity
    {
        public uint ProcessId;
        public uint Reserved;
        public ulong CreationTime100ns;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct CaptureRequest
    {
        public uint Size;
        public uint Version;
        public ProcessIdentity Process;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct CpuGroup
    {
        public uint Size;
        public uint Version;
        public uint GroupId;
        public uint LogicalProcessorCount;
        public ulong Kernel;
        public ulong User;
        public ulong Idle;
        public ulong Dpc;
        public ulong Isr;
    }

    [InlineArray(MaxCpuGroups)]
    internal struct CpuGroups
    {
        private CpuGroup element;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct CpuSnapshot
    {
        public uint Size;
        public uint Version;
        public MetricSource Source;
        public MetricStatus Status;
        public Clock ClockId;
        public ulong Timestamp100ns;
        public ProcessIdentity Process;
        public uint GroupCount;
        public uint ExpectedGroupCount;
        public uint TargetPresent;
        public uint Reserved;
        public ulong ProcessKernel;
        public ulong ProcessUser;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct PercentMetric
    {
        public MetricStatus Status;
        public uint Reserved;
        public double Percent;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct CpuResult
    {
        public uint Size;
        public uint Version;
        public MetricSource Source;
        public MetricStatus Status;
        public ProcessIdentity Process;
        public Clock ClockId;
        public ulong Begin100ns;
        public ulong End100ns;
        public PercentMetric SystemUtilization;
        public PercentMetric ProcessUtilization;
        public PercentMetric InterruptUtilization;
        public PercentMetric OtherOrUnattributedUtilization;
        public PercentMetric ProcessUtility;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct CpuCaptureResult
    {
        public uint Size;
        public uint Version;
        public uint ErrorCode;
        public ErrorDomain ErrorDomain;
        public ulong Begin100ns;
        public ulong End100ns;
        public CpuSnapshot Snapshot;
        public CpuGroups Groups;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct ByteMetric
    {
        public MetricStatus Status;
        public ByteUnit Units;
        public ulong Value;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct MemoryResult
    {
        public uint Size;
        public uint Version;
        public MetricSource Source;
        public MetricStatus Status;
        public ProcessIdentity Process;
        public Clock ClockId;
        public ulong Begin100ns;
        public ulong End100ns;
        public uint Win32Error;
        public uint Reserved;
        public ByteMetric PrivateWorkingSet;
        public ByteMetric TotalWorkingSet;
        public ByteMetric PrivateCommit;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct GpuRawEngine
    {
        public uint LuidHigh;
        public uint LuidLow;
        public uint Physical;
        public uint Engine;
        public uint DuplicateIndex;
        public MetricStatus Status;
        public uint PdhStatus;
        public uint CounterType;
        public ulong RunningTime;
        public ulong Timer;
        public ulong Timestamp100ns;
    }

    [InlineArray(MaxGpuRows)]
    internal struct GpuRawEngines
    {
        private GpuRawEngine element;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct GpuSnapshot
    {
        public uint Size;
        public uint Version;
        public MetricSource Source;
        public MetricStatus Status;
        public ProcessIdentity Process;
        public Clock ClockId;
        public ulong Sample100ns;
        public ulong Begin100ns;
        public ulong End100ns;
        public Clock AcquisitionClockId;
        public uint PdhError;
        public uint RowCount;
        public uint Win32Error;
        public uint ObservedInstanceCount;
        public GpuRawEngines Rows;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct GpuEngineUsage
    {
        public uint LuidHigh;
        public uint LuidLow;
        public uint Physical;
        public uint Engine;
        public MetricStatus Status;
        public uint Reserved;
        public double Percent;
    }

    [InlineArray(MaxGpuRows)]
    internal struct GpuEngineUsages
    {
        private GpuEngineUsage element;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct GpuResult
    {
        public uint Size;
        public uint Version;
        public MetricSource Source;
        public MetricStatus Status;
        public ProcessIdentity Process;
        public Clock ClockId;
        public ulong Begin100ns;
        public ulong End100ns;
        public PercentMetric Utilization;
        public uint EngineCount;
        public uint Reserved;
        public GpuEngineUsages Engines;
        public ByteMetric DedicatedCommitted;
        public ByteMetric SharedCommitted;
        public ByteMetric DedicatedResident;
        public ByteMetric SharedResident;
    }

    internal const uint LedgerVersion = 1;
    internal const int LedgerSplits = 5;
    internal enum LedgerRecordKind : uint
    {
        Regions = 1,
        Heaps,
        Blocks,
        Threads,
        Mappings,
        Unknown,
        TagTables,
        TagEntries,
        TagSites,
        TagMemory
    }
    internal enum LedgerTagKind : uint
    {
        Heap,
        VirtualAlloc,
        Mapped
    }
    internal enum LedgerCategory : uint
    {
        Heap = 1,
        Stack,
        ShadowStack,
        Image,
        Mapped,
        Managed,
        Teb,
        Other,
        Private
    }

    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal unsafe struct LedgerRequest
    {
        internal uint Size;
        internal uint Version;
        internal ProcessIdentity Process;
        internal char* NtdllPdb;
        internal ulong CopyLimitBytes;
        internal uint SuspendLimitMs;
        internal uint Reserved;
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal unsafe struct LedgerSummary
    {
        internal const int TextLength = 256;
        internal uint Size;
        internal uint Version;
        internal uint Status;
        internal uint HeapDetail;
        internal ProcessIdentity Process;
        internal ulong StartFileTime100ns;
        internal ulong QpcFrequency;
        internal ulong StartQpc;
        internal ulong EndQpc;
        internal ulong SuspendedQpc;
        internal ulong CounterBefore;
        internal ulong CounterAfter;
        internal ulong CounterAfterReads;
        internal ulong VisibleBytes;
        internal ulong FailedPages;
        internal ulong BlockCount;
        internal ulong HeapBytesCopied;
        internal uint ReleaseFailed;
        internal uint CoreClrLoaded;
        internal uint TagsRead;
        internal uint HeapPagesAbsent;
        internal fixed char Reason[TextLength];
        internal fixed char HeapReason[TextLength];
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct LedgerRegion
    {
        internal ulong Address;
        internal ulong Bytes;
        internal ulong Allocation;
        internal ulong Owner;
        internal ulong PrivateResidentBytes;
        internal ulong ResidentBytes;
        internal uint Protection;
        internal uint Type;
        internal LedgerCategory Category;
        internal uint Reserved;
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal unsafe struct LedgerHeap
    {
        internal const int ErrorLength = 96;
        internal ulong Address;
        internal uint SegmentHeap;
        internal uint Errors;
        internal ulong Blocks;
        internal ulong RequestedBytes;
        internal fixed ulong ResidentBytes[LedgerSplits];
        internal fixed ulong NonResidentBytes[LedgerSplits];
        internal fixed char FirstError[ErrorLength];
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct LedgerBlock
    {
        internal ulong Address;
        internal ulong RequestedBytes;
        internal ulong ResidentBytes;
        internal uint HeapIndex;
        internal ushort Backend;
        internal ushort SizeUnknown;
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct LedgerThread
    {
        internal uint ThreadId;
        internal uint TebAbsent;
        internal ulong Teb;
        internal ulong StartAddress;
        internal ulong StackAllocation;
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal unsafe struct LedgerMapping
    {
        internal const int PathLength = 520;
        internal ulong Address;
        internal ulong Bytes;
        internal fixed char Path[PathLength];
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct LedgerUnknownRange
    {
        internal ulong Address;
        internal ulong Length;
        internal ulong Bytes;
        internal ulong Allocation;
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal unsafe struct LedgerTagTable
    {
        internal const int LabelLength = 32;
        internal const int ProblemLength = 96;
        internal ulong Module;
        internal ulong Address;
        internal ulong Entries;
        internal ulong Inner;
        internal ulong Repeated;
        internal ulong Dropped;
        internal ulong Replaced;
        internal ulong UntrackedFrees;
        internal uint SiteOverflows;
        internal uint BusyShards;
        internal uint Layer;
        internal uint Flags;
        internal uint StackThreshold;
        internal uint Reserved;
        internal fixed byte Label[LabelLength];
        internal fixed char Problem[ProblemLength];
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct LedgerTagEntry
    {
        internal const uint NoSite = uint.MaxValue;
        internal ulong Address;
        internal ulong Bytes;
        internal ulong Caller;
        internal LedgerTagKind Kind;
        internal uint SizeInMib;
        internal uint Table;
        internal uint Site;
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal unsafe struct LedgerTagSite
    {
        internal const int FrameLimit = 14;
        internal const int NameLength = 64;
        internal uint Table;
        internal uint PoolTag;
        internal uint FrameCount;
        internal uint Reserved;
        internal fixed ulong Frames[FrameLimit];
        internal fixed byte Name[NameLength];
    }
    [StructLayout(LayoutKind.Sequential, Pack = 8)]
    internal struct LedgerTagMemory
    {
        internal ulong Address;
        internal ulong Bytes;
        internal uint Table;
        internal uint Reserved;
    }

    internal static uint SizeOf<T>()
        where T : unmanaged => checked((uint)Unsafe.SizeOf<T>());
    internal static CaptureRequest Request(ProcessInstanceKey target, uint version)
    {
        target.Validate();
        if (target.CreationTimeFileTime is not > 0)
        {
            throw new ArgumentException("Native sampling requires the target's actual creation time.", nameof(target));
        }

        return new()
        {
            Size = SizeOf<CaptureRequest>(),
            Version = version,
            Process = new()
            {
                ProcessId = target.ProcessId,
                CreationTime100ns = checked((ulong)target.CreationTimeFileTime.Value)
            }
        };
    }

    internal static void RequireProcess(in ProcessIdentity process, ProcessInstanceKey target)
    {
        target.Validate();
        if (target.CreationTimeFileTime is not > 0 ||
process.Reserved != 0 ||
process.ProcessId != target.ProcessId ||
process.CreationTime100ns != checked((ulong)target.CreationTimeFileTime.Value))
        {
            throw new InvalidDataException("Native metric data does not match the selected process instance.");
        }
    }
}
