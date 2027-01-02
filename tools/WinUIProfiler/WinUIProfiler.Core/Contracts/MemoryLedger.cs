using System.Text.Json.Serialization;

namespace WinUIProfiler.Contracts;

// Where a process's private working set goes. Every resident private byte is in exactly one row at each level, so the
// rows without a parent sum to TotalBytes and children sum to their parent.
public sealed record MemoryLedger(
    [property: JsonRequired] int Version,
    [property: JsonRequired] string Domain,         // "cpu"; graphics memory would be another domain, never added to this one
    [property: JsonRequired] string Status,         // complete, partial or failed
    [property: JsonRequired] string? Reason,
    [property: JsonRequired] string HeapDetail,     // available or unavailable
    [property: JsonRequired] string? HeapDetailReason,
    [property: JsonRequired] string Detail,         // full, or summary when only the top rows were kept for size
    [property: JsonRequired] string Phase,          // beforeInjection or afterInjection
    [property: JsonRequired] DateTime StartUtc,
    [property: JsonRequired] long QpcFrequency,
    [property: JsonRequired] long StartQpc,
    [property: JsonRequired] long EndQpc,           // the end of the page walk
    [property: JsonRequired] long ProcessAgeMs,
    [property: JsonRequired] double SuspendedMs,
    [property: JsonRequired] long? CounterBefore,   // the private working set Windows reported just before the walk
    [property: JsonRequired] long? CounterAfter,
    [property: JsonRequired] long VisibleBytes,     // the resident private pages the walk found
    [property: JsonRequired] long TotalBytes,       // the sum of the top rows
    [property: JsonRequired] long? DifferenceBytes, // TotalBytes - CounterBefore
    [property: JsonRequired] long NonResidentLiveBytes, // live heap blocks on pages outside the working set; not in any row
    [property: JsonRequired] long PagesFaultedByRead,
    [property: JsonRequired] long FailedPages,
    [property: JsonRequired] string? Symbols,       // the ntdll PDB the heap layout came from
    [property: JsonRequired] IReadOnlyList<MemoryLedgerBinary> Binaries,
    [property: JsonRequired] IReadOnlyList<MemoryLedgerRow> Rows,
    [property: JsonRequired] IReadOnlyList<MemoryLedgerUnknownRange> UnknownRanges,
    [property: JsonRequired] long OmittedUnknownRanges,
    [property: JsonRequired] long OmittedUnknownBytes,
    [property: JsonRequired] long RegionCount,
    [property: JsonRequired] long BlockCount,
    [property: JsonRequired] IReadOnlyList<string> Notes,
    // Who uses the memory. Null in ledgers saved before this existed and when it could not be worked out; Notes then says why.
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] MemoryAttribution? Attribution = null,
    // Which elements and resources use it. Null unless the process has DLLs that can say so; Notes says when reading them failed.
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] MemoryObjectMap? Objects = null,
    // The same bytes again, grouped in several ways. Null in ledgers saved before this existed and when it was left out; Notes then says why.
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] MemoryBreakdown? Breakdown = null)
{
    public const int CurrentVersion = 1;
    public const string Complete = "complete";
    public const string Partial = "partial";
    public const string Failed = "failed";
    public const string Available = "available";
    public const string Unavailable = "unavailable";
    public const string FullDetail = "full";
    public const string SummaryDetail = "summary";
    public const string BeforeInjection = "beforeInjection";
    public const string AfterInjection = "afterInjection";
    public const string NotCaptured = "Memory was not captured.";

    // How far the walk's own count is from the counter, in percent. TotalBytes hides this in the "not visible" row.
    [JsonIgnore]
    public double? VisibleDifferencePercent =>
        CounterBefore is > 0 and { } counter ? 100.0 * (VisibleBytes - counter) / counter : null;
}

// Level is region, layer, type or object. Tag, StackId and ObjectId are for later attribution and are null now.
public sealed record MemoryLedgerRow(
    [property: JsonRequired] string Id,
    [property: JsonRequired] string? ParentId,
    [property: JsonRequired] string Level,
    [property: JsonRequired] string Kind,
    [property: JsonRequired] string Name,
    [property: JsonRequired] long Bytes,
    bool Heuristic = false,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Tag = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? StackId = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? ObjectId = null);

// A loaded WinUI or compositor DLL. Sha256 is null when the file could not be read.
public sealed record MemoryLedgerBinary(
    [property: JsonRequired] string Path,
    [property: JsonRequired] string? Version,
    [property: JsonRequired] string? Sha256);

// Addresses are hexadecimal text, as elsewhere in snapshots. Bytes is how much of the range has no owner.
public sealed record MemoryLedgerUnknownRange(
    [property: JsonRequired] string Address,
    [property: JsonRequired] long Length,
    [property: JsonRequired] long Bytes,
    [property: JsonRequired] string Allocation);
