#pragma once
#include <stdint.h>

#define WUP_METRICS_VERSION 2u
#define WUP_S_OK 0u
#define WUP_E_INVALIDARG 0x80070057u
#define WUP_MAX_CPU_GROUPS 64u

#pragma pack(push, 8)

#ifdef __cplusplus
#define WUP_ABI_NOEXCEPT noexcept
extern "C" {
#else
#define WUP_ABI_NOEXCEPT
#endif

typedef uint32_t WupMetricStatus;
enum {
    WupOk = 0, WupWarmup = 1, WupUnavailable = 2, WupPartial = 3,
    WupCounterReset = 4, WupTargetMissing = 5, WupIdentityChanged = 6
};
typedef uint32_t WupMetricSource;
enum {
    WupSyntheticCpuSnapshot = 1, WupNtGroupProcessTimesCompatibility = 2,
    WupSyntheticMemory = 3, WupProcessMemoryEx2 = 4, WupProcessMemoryEx = 5,
    WupNtProcessSnapshotCpu = 9, WupNtProcessSnapshotMemory = 10
};

typedef struct WupProcessIdentity {
    uint32_t pid;
    uint32_t reserved;
    uint64_t creation_filetime_100ns;
} WupProcessIdentity;

/* Cumulative system 100 ns units. Kernel includes idle, DPC and ISR. */
typedef struct WupCpuGroup {
    uint32_t size;
    uint32_t version;
    uint32_t group_id;
    uint32_t logical_processor_count;
    uint64_t kernel;
    uint64_t user;
    uint64_t idle;
    uint64_t dpc;
    uint64_t isr;
} WupCpuGroup;

typedef struct WupCpuSnapshot {
    uint32_t size;
    uint32_t version;
    WupMetricSource source;
    WupMetricStatus status;
    uint64_t clock_id;
    uint64_t timestamp_100ns;
    WupProcessIdentity process;
    uint32_t group_count;
    uint32_t expected_group_count;
    uint32_t target_present;
    uint32_t reserved;
    uint64_t process_kernel;
    uint64_t process_user;
} WupCpuSnapshot;

typedef struct WupCpuMetric {
    WupMetricStatus status;
    uint32_t reserved;
    double percent;
} WupCpuMetric;

typedef struct WupCpuResult {
    uint32_t size;
    uint32_t version;
    WupMetricSource source;
    WupMetricStatus status;
    WupProcessIdentity process;
    uint64_t clock_id;
    uint64_t begin_100ns;
    uint64_t end_100ns;
    WupCpuMetric system_utilization;
    WupCpuMetric process_utilization;
    WupCpuMetric interrupt_utilization;
    WupCpuMetric other_or_unattributed_utilization;
    WupCpuMetric process_utility;
} WupCpuResult;

/* Caller owns all buffers. Sizes/counts describe accessible storage.
   Null previous means warmup. No retained state, allocation or OS calls.
   Nonzero HRESULT leaves output untouched, including on version/size mismatch. */
uint32_t WupNormalizeCpu(
    const WupCpuSnapshot* previous, const WupCpuGroup* previous_groups,
    const WupCpuSnapshot* current, const WupCpuGroup* current_groups,
    WupCpuResult* output, uint32_t output_size) WUP_ABI_NOEXCEPT;

#define WUP_MEMORY_VERSION 1u
typedef struct WupMemoryRequest {
    uint32_t size;
    uint32_t version;
    WupProcessIdentity process;
} WupMemoryRequest;

typedef struct WupByteMetric {
    WupMetricStatus status;
    uint32_t units; /* WupBytes. Missing value is UINT64_MAX, status is authoritative. */
    uint64_t value;
} WupByteMetric;
enum { WupBytes = 1 };

typedef struct WupMemoryResult {
    uint32_t size;
    uint32_t version;
    WupMetricSource source;
    WupMetricStatus status;
    WupProcessIdentity process;
    uint64_t clock_id;
    uint64_t acquisition_begin_100ns;
    uint64_t acquisition_end_100ns;
    uint32_t win32_error;
    uint32_t reserved;
    WupByteMetric private_working_set;
    WupByteMetric total_working_set;
    WupByteMetric private_commit;
} WupMemoryResult;

/* Borrowed Windows HANDLE with QUERY_LIMITED_INFORMATION | SYNCHRONIZE access.
   Invalid ABI arguments leave output untouched; OS failures produce missing metrics. */
uint32_t WupCaptureProcessMemory(void* process_handle, const WupMemoryRequest* request,
    WupMemoryResult* output, uint32_t output_size) WUP_ABI_NOEXCEPT;

#define WUP_CPU_CAPTURE_VERSION 1u
typedef struct WupCpuCaptureRequest {
    uint32_t size;
    uint32_t version;
    WupProcessIdentity process;
} WupCpuCaptureRequest;

typedef struct WupCpuCaptureResult {
    uint32_t size;
    uint32_t version;
    uint32_t error_code;
    uint32_t error_domain; /* 0 none; 1 Win32; 2 NTSTATUS. */
    uint64_t acquisition_begin_100ns;
    uint64_t acquisition_end_100ns;
    WupCpuSnapshot snapshot;
    WupCpuGroup groups[WUP_MAX_CPU_GROUPS];
} WupCpuCaptureResult;

/* Stateless capture. Normalize with a null previous snapshot for initial warmup.
   Only groups below snapshot.group_count exist; status governs all counters. */
uint32_t WupCaptureCpu(void* process_handle, const WupCpuCaptureRequest* request,
    WupCpuCaptureResult* output, uint32_t output_size) WUP_ABI_NOEXCEPT;

#define WUP_GPU_VERSION 1u
#define WUP_MAX_GPU_ROWS 256u
enum { WupEnglishPdhGpuEngine = 6 };
typedef struct WupGpuRequest {
    uint32_t size;
    uint32_t version;
    WupProcessIdentity process;
} WupGpuRequest;
typedef struct WupGpuRawEngine {
    uint32_t luid_high;
    uint32_t luid_low;
    uint32_t physical;
    uint32_t engine;
    uint32_t duplicate_index;
    uint32_t status;
    uint32_t pdh_status;
    uint32_t counter_type;
    uint64_t running_time;
    uint64_t timer;
    uint64_t timestamp_filetime_100ns;
} WupGpuRawEngine;
typedef struct WupGpuSnapshot {
    uint32_t size;
    uint32_t version;
    uint32_t source;
    uint32_t status;
    WupProcessIdentity process;
    uint64_t clock_id;
    uint64_t sample_filetime_100ns;
    uint64_t acquisition_begin_100ns;
    uint64_t acquisition_end_100ns;
    uint64_t acquisition_clock_id;
    uint32_t pdh_error;
    uint32_t row_count;
    uint32_t win32_error;
    uint32_t observed_instance_count;
    WupGpuRawEngine rows[WUP_MAX_GPU_ROWS];
} WupGpuSnapshot;
typedef struct WupGpuEngineUsage {
    uint32_t luid_high;
    uint32_t luid_low;
    uint32_t physical;
    uint32_t engine;
    uint32_t status;
    uint32_t reserved;
    double percent;
} WupGpuEngineUsage;
typedef struct WupGpuResult {
    uint32_t size;
    uint32_t version;
    uint32_t source;
    uint32_t status;
    WupProcessIdentity process;
    uint64_t clock_id;
    uint64_t begin_100ns;
    uint64_t end_100ns;
    WupCpuMetric utilization;
    uint32_t engine_count;
    uint32_t reserved;
    WupGpuEngineUsage engines[WUP_MAX_GPU_ROWS];
    WupByteMetric dedicated_committed;
    WupByteMetric shared_committed;
    WupByteMetric dedicated_resident;
    WupByteMetric shared_resident;
} WupGpuResult;
uint32_t WupCaptureGpu(void* process_handle, const WupGpuRequest* request,
    WupGpuSnapshot* output, uint32_t output_size) WUP_ABI_NOEXCEPT;
uint32_t WupNormalizeGpu(const WupGpuSnapshot* previous, const WupGpuSnapshot* current,
    WupGpuResult* output, uint32_t output_size) WUP_ABI_NOEXCEPT;

/* Memory ledger: a page walk of one briefly suspended process. Counters use UINT64_MAX when unknown. */
#define WUP_LEDGER_VERSION 1u
#define WUP_LEDGER_TEXT 256u
#define WUP_LEDGER_PATH 520u
#define WUP_LEDGER_FRAMES 14u
#define WUP_LEDGER_NO_SITE UINT32_MAX
enum { WupLedgerComplete = 0, WupLedgerPartial = 1, WupLedgerFailed = 2 };
enum {
    WupLedgerHeap = 1, WupLedgerStack = 2, WupLedgerShadowStack = 3, WupLedgerImage = 4, WupLedgerMapped = 5,
    WupLedgerManaged = 6, WupLedgerTeb = 7, WupLedgerOther = 8, WupLedgerPrivate = 9
};
/* VS blocks are separate: a freed VS block under one page can still be marked in use. */
enum {
    WupLedgerLive = 0, WupLedgerLiveVs = 1, WupLedgerLiveVsSmall = 2, WupLedgerOverhead = 3, WupLedgerFree = 4,
    WupLedgerSplits = 5
};
enum {
    WupLedgerNt = 1, WupLedgerNtLfh = 2, WupLedgerNtLarge = 3, WupLedgerPageRange = 4, WupLedgerLfh = 5,
    WupLedgerVs = 6, WupLedgerLarge = 7
};
enum {
    WupLedgerRegions = 1, WupLedgerHeaps = 2, WupLedgerBlocks = 3, WupLedgerThreads = 4, WupLedgerMappings = 5,
    WupLedgerUnknown = 6, WupLedgerTagTables = 7, WupLedgerTagEntries = 8, WupLedgerTagSites = 9, WupLedgerTagMemories = 10
};
typedef struct WupLedgerRequest {
    uint32_t size;
    uint32_t version;
    WupProcessIdentity process;
    const wchar_t* ntdll_pdb; /* null: region ledger only */
    uint64_t copy_limit_bytes;
    uint32_t suspend_limit_ms;
    uint32_t reserved;
} WupLedgerRequest;
typedef struct WupLedgerSummary {
    uint32_t size;
    uint32_t version;
    uint32_t status;
    uint32_t heap_detail;
    WupProcessIdentity process;
    uint64_t start_filetime_100ns;
    uint64_t qpc_frequency;
    uint64_t start_qpc;
    uint64_t end_qpc; /* end of the page walk */
    uint64_t suspended_qpc;
    uint64_t counter_before;
    uint64_t counter_after;
    uint64_t counter_after_reads;
    uint64_t visible_bytes;
    uint64_t failed_pages;
    uint64_t block_count;
    uint64_t heap_bytes_copied;
    uint32_t release_failed;
    uint32_t coreclr_loaded;
    uint32_t tags_read; /* 0: the limits ended the search for allocation tag tables early; 2: pages that can hold a table were absent */
    uint32_t heap_pages_absent; /* pages with heap structures that were outside the working set, so they were not read */
    wchar_t reason[WUP_LEDGER_TEXT];
    wchar_t heap_reason[WUP_LEDGER_TEXT];
} WupLedgerSummary;
/* owner: heap or module base, or thread ID for a stack. */
typedef struct WupLedgerRegion {
    uint64_t address;
    uint64_t bytes;
    uint64_t allocation;
    uint64_t owner;
    uint64_t private_resident_bytes;
    uint64_t resident_bytes;
    uint32_t protection;
    uint32_t type;
    uint32_t category;
    uint32_t reserved;
} WupLedgerRegion;
typedef struct WupLedgerHeapRecord {
    uint64_t address;
    uint32_t segment_heap;
    uint32_t errors;
    uint64_t blocks;
    uint64_t requested_bytes;
    uint64_t resident_bytes[WupLedgerSplits];
    uint64_t non_resident_bytes[WupLedgerSplits];
    wchar_t first_error[96];
} WupLedgerHeapRecord;
typedef struct WupLedgerBlock {
    uint64_t address;
    uint64_t requested_bytes;
    uint64_t resident_bytes;
    uint32_t heap_index;
    uint16_t backend;
    uint16_t size_unknown; /* the page with the size is outside the working set, so requested_bytes is the block's capacity */
} WupLedgerBlock;
typedef struct WupLedgerThread {
    uint32_t thread_id;
    uint32_t teb_absent; /* the TEB is outside the working set, so the stack is not known */
    uint64_t teb;
    uint64_t start_address;
    uint64_t stack_allocation;
} WupLedgerThread;
typedef struct WupLedgerMapping {
    uint64_t address;
    uint64_t bytes;
    wchar_t path[WUP_LEDGER_PATH];
} WupLedgerMapping;
typedef struct WupLedgerUnknownRange {
    uint64_t address;
    uint64_t length;
    uint64_t bytes;
    uint64_t allocation;
} WupLedgerUnknownRange;
/* One module's allocation tag table. inner entries lie in memory another block covers, so they are only counted. */
typedef struct WupLedgerTagTable {
    uint64_t module;
    uint64_t address;
    uint64_t entries;
    uint64_t inner;
    uint64_t repeated;
    uint64_t dropped;
    uint64_t replaced;
    uint64_t untracked_frees;
    uint32_t site_overflows;
    uint32_t busy_shards;
    uint32_t layer;
    uint32_t flags;
    uint32_t stack_threshold;
    uint32_t reserved;
    char label[32];
    wchar_t problem[96];
} WupLedgerTagTable;
/* kind: 0 heap, 1 VirtualAlloc, 2 mapped view. caller: absolute return address, or 0 when unknown.
   site: index into the site records, or WUP_LEDGER_NO_SITE. */
typedef struct WupLedgerTagEntry {
    uint64_t address;
    uint64_t bytes;
    uint64_t caller;
    uint32_t kind;
    uint32_t size_in_mib;
    uint32_t table;
    uint32_t site;
} WupLedgerTagEntry;
typedef struct WupLedgerTagSite {
    uint32_t table;
    uint32_t pool_tag;
    uint32_t frame_count;
    uint32_t reserved;
    uint64_t frames[WUP_LEDGER_FRAMES]; /* absolute return addresses, innermost first */
    char name[64];
} WupLedgerTagSite;
/* A buffer the table says it owns. It may already be freed, so check it against the regions. */
typedef struct WupLedgerTagMemory {
    uint64_t address;
    uint64_t bytes;
    uint32_t table;
    uint32_t reserved;
} WupLedgerTagMemory;
/* One capture per handle. Abort is safe from another thread until Close; Close only after Capture returned. */
uint32_t WupLedgerCreate(void** ledger) WUP_ABI_NOEXCEPT;
uint32_t WupLedgerCapture(void* ledger, const WupLedgerRequest* request, WupLedgerSummary* output,
    uint32_t output_size) WUP_ABI_NOEXCEPT;
void WupLedgerAbort(void* ledger) WUP_ABI_NOEXCEPT;
/* The records stay valid until Close. */
uint32_t WupLedgerRead(void* ledger, uint32_t kind, const void** records, uint64_t* count,
    uint32_t* record_size) WUP_ABI_NOEXCEPT;
void WupLedgerClose(void* ledger) WUP_ABI_NOEXCEPT;

#ifdef __cplusplus
}

static_assert(sizeof(WupProcessIdentity) == 16);
static_assert(sizeof(WupCpuGroup) == 56);
static_assert(sizeof(WupCpuSnapshot) == 80);
static_assert(sizeof(WupCpuMetric) == 16);
static_assert(sizeof(WupCpuResult) == 136);
static_assert(sizeof(WupMemoryRequest) == 24);
static_assert(sizeof(WupByteMetric) == 16);
static_assert(sizeof(WupMemoryResult) == 112);
static_assert(sizeof(WupCpuCaptureRequest) == 24);
static_assert(sizeof(WupCpuCaptureResult) == 3696);
static_assert(sizeof(WupGpuRequest) == 24);
static_assert(sizeof(WupGpuRawEngine) == 56);
static_assert(sizeof(WupGpuSnapshot) == 14424);
static_assert(sizeof(WupGpuEngineUsage) == 32);
static_assert(sizeof(WupGpuResult) == 8336);
static_assert(sizeof(WupLedgerRequest) == 48);
static_assert(sizeof(WupLedgerSummary) == 1168);
static_assert(sizeof(WupLedgerRegion) == 64);
static_assert(sizeof(WupLedgerHeapRecord) == 304);
static_assert(sizeof(WupLedgerBlock) == 32);
static_assert(sizeof(WupLedgerThread) == 32);
static_assert(sizeof(WupLedgerMapping) == 1056);
static_assert(sizeof(WupLedgerUnknownRange) == 32);
static_assert(sizeof(WupLedgerTagTable) == 312);
static_assert(sizeof(WupLedgerTagEntry) == 40);
static_assert(sizeof(WupLedgerTagSite) == 192);
static_assert(sizeof(WupLedgerTagMemory) == 24);
#endif

#pragma pack(pop)
