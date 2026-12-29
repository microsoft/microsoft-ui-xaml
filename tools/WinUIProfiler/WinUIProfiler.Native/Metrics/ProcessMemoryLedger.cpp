#include "ProcessMemoryLedger.h"
#include <TlHelp32.h>
#include <winternl.h>
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <exception>
#include <memory>
#include <optional>
#include <string_view>

namespace
{
using namespace wup::detail;
constexpr LONG Cancelled = static_cast<LONG>(0xC0000120);
constexpr LONG LimitPassed = static_cast<LONG>(0xC00000B5);
constexpr LONG NotImplemented = static_cast<LONG>(0xC0000002);
constexpr size_t WalkBatch = 65536;
constexpr size_t MaximumThreads = 65536;
constexpr uint64_t TebBytes = 0x3000;
// NT_TIB.StackLimit and TEB.DeallocationStack have fixed places in the 64-bit ABI.
constexpr uint64_t TebStackLimit = 0x10;
constexpr uint64_t TebDeallocationStack = 0x1478;
constexpr uint64_t ManagedReserve = 32ull << 30;

uint64_t Now()
{
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return static_cast<uint64_t>(value.QuadPart);
}

void SetText(wchar_t (&target)[WUP_LEDGER_TEXT], const std::wstring& text)
{
    wcsncpy_s(target, text.c_str(), _TRUNCATE);
}

template <typename T>
T Ntdll(const char* name)
{
    const auto address = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name);
    T function{};
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

struct HandleCloser
{
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

using CreateState = LONG(NTAPI*)(HANDLE*, ACCESS_MASK, void*, HANDLE, ULONG64);
using ChangeState = LONG(NTAPI*)(HANDLE, HANDLE, ULONG, void*, SIZE_T, ULONG64);
using QueryInformation = LONG(NTAPI*)(HANDLE, ULONG, void*, ULONG, ULONG*);

HANDLE OpenTarget(uint32_t pid)
{
    return OpenProcess(PROCESS_SET_INFORMATION | PROCESS_SUSPEND_RESUME | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ |
            SYNCHRONIZE,
        FALSE, pid);
}

// A target must not stay stopped while other programs keep this thread off a busy processor.
class HighPriority
{
public:
    HighPriority() : previous_(GetThreadPriority(GetCurrentThread()))
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    }
    ~HighPriority()
    {
        SetThreadPriority(GetCurrentThread(), previous_ == THREAD_PRIORITY_ERROR_RETURN ? 0 : previous_);
    }
    HighPriority(const HighPriority&) = delete;
    HighPriority& operator=(const HighPriority&) = delete;

private:
    int previous_;
};

BOOL CloseTarget(HANDLE handle)
{
    return CloseHandle(handle);
}

LONG CreateTargetState(HANDLE* state, HANDLE process)
{
    const auto create = Ntdll<CreateState>("NtCreateProcessStateChange");
    return create ? create(state, MAXIMUM_ALLOWED, nullptr, process, 0) : NotImplemented;
}

LONG SuspendTarget(HANDLE state, HANDLE process)
{
    const auto change = Ntdll<ChangeState>("NtChangeProcessState");
    return change ? change(state, process, 0, nullptr, 0, 0) : NotImplemented;
}

// The system-wide process list is slow on a busy machine, so the counter is read through the open handle.
BOOL ReadCounter(HANDLE process, const WupProcessIdentity* identity, uint64_t* bytes)
{
    FILETIME creation{};
    FILETIME unused[3]{};
    PROCESS_MEMORY_COUNTERS_EX2 counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessTimes(process, &creation, &unused[0], &unused[1], &unused[2]) ||
        ((static_cast<uint64_t>(creation.dwHighDateTime) << 32) | creation.dwLowDateTime) !=
            identity->creation_filetime_100ns ||
        WaitForSingleObject(process, 0) == WAIT_OBJECT_0 ||
        !GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)))
    {
        return FALSE;
    }
    *bytes = counters.PrivateWorkingSetSize;
    return TRUE;
}

SIZE_T QueryRegion(HANDLE process, uint64_t address, MEMORY_BASIC_INFORMATION* region)
{
    return VirtualQueryEx(process, reinterpret_cast<const void*>(address), region, sizeof(*region));
}

BOOL QueryPages(HANDLE process, PSAPI_WORKING_SET_EX_INFORMATION* pages, uint32_t bytes)
{
    return QueryWorkingSetEx(process, pages, bytes);
}

BOOL ReadTarget(HANDLE process, uint64_t address, void* buffer, SIZE_T bytes, SIZE_T* read)
{
    return ReadProcessMemory(process, reinterpret_cast<const void*>(address), buffer, bytes, read);
}

uint32_t ListThreads(uint32_t pid, WupLedgerThread* threads, uint32_t capacity)
{
    const auto query = Ntdll<QueryInformation>("NtQueryInformationThread");
    const auto raw = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (!query || raw == INVALID_HANDLE_VALUE)
    {
        return 0;
    }
    const Handle snapshot(raw);
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    uint32_t count = 0;
    for (BOOL more = Thread32First(raw, &entry); more && count < capacity; more = Thread32Next(raw, &entry))
    {
        if (entry.th32OwnerProcessID != pid)
        {
            continue;
        }
        const Handle thread(OpenThread(THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID));
        struct
        {
            uint64_t status;
            uint64_t teb;
            uint64_t other[4];
        } basic{};
        if (!thread || query(thread.get(), 0, &basic, sizeof(basic), nullptr) < 0 || !basic.teb)
        {
            continue;
        }
        uint64_t start = 0;
        constexpr ULONG startAddress = 9;
        query(thread.get(), startAddress, &start, sizeof(start), nullptr);
        threads[count++] = {entry.th32ThreadID, 0, basic.teb, start, 0};
    }
    return count;
}

uint64_t TargetPeb(HANDLE process)
{
    const auto query = Ntdll<QueryInformation>("NtQueryInformationProcess");
    PROCESS_BASIC_INFORMATION basic{};
    return query && query(process, 0, &basic, sizeof(basic), nullptr) >= 0 ?
        reinterpret_cast<uint64_t>(basic.PebBaseAddress) :
        0;
}

BOOL SameMachine(HANDLE process)
{
    PROCESS_MACHINE_INFORMATION target{};
    PROCESS_MACHINE_INFORMATION self{};
    return GetProcessInformation(process, ProcessMachineTypeInfo, &target, sizeof(target)) &&
        GetProcessInformation(GetCurrentProcess(), ProcessMachineTypeInfo, &self, sizeof(self)) &&
        target.ProcessMachine == self.ProcessMachine;
}

BOOL MappingName(HANDLE process, uint64_t address, wchar_t* path, uint32_t characters)
{
    const auto length = GetModuleFileNameExW(process, reinterpret_cast<HMODULE>(address), path, characters);
    return (length && length < characters - 1) ||
        GetMappedFileNameW(process, reinterpret_cast<void*>(address), path, characters);
}

BOOL ReadLayout(const wchar_t* pdb, HeapLayout* layout, wchar_t* error, uint32_t characters)
{
    std::wstring text;
    const bool ok = LoadHeapLayout(pdb, *layout, text);
    wcsncpy_s(error, characters, text.c_str(), _TRUNCATE);
    return ok;
}

#ifdef WUP_LEDGER_TESTS
LedgerApi g_testApi;
bool g_useTestApi = false;
#endif

const LedgerApi& Api()
{
#ifdef WUP_LEDGER_TESTS
    if (g_useTestApi)
    {
        return g_testApi;
    }
#endif
    return WindowsLedgerApi();
}
}

const wup::detail::LedgerApi& wup::detail::WindowsLedgerApi()
{
    static const LedgerApi api = []
    {
        SYSTEM_INFO system{};
        GetSystemInfo(&system);
        return LedgerApi{OpenTarget, CloseTarget, CreateTargetState, SuspendTarget, ReadCounter, QueryRegion,
            QueryPages, ReadTarget, ListThreads, TargetPeb, SameMachine, MappingName, ReadLayout,
            reinterpret_cast<uint64_t>(GetModuleHandleW(L"ntdll.dll")),
            reinterpret_cast<uint64_t>(system.lpMaximumApplicationAddress) + 1};
    }();
    return api;
}

wup::detail::SuspendLease::SuspendLease(const LedgerApi& api) : api_(api)
{
    wake_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    released_ = wake_ ? CreateEventW(nullptr, TRUE, FALSE, nullptr) : nullptr;
    if (!released_)
    {
        if (wake_)
        {
            CloseHandle(wake_);
        }
        throw std::bad_alloc();
    }
}

wup::detail::SuspendLease::~SuspendLease()
{
    Release();
    CloseHandle(wake_);
    CloseHandle(released_);
}

bool wup::detail::SuspendLease::Close(State from)
{
    if (!state_.compare_exchange_strong(from, State::Releasing))
    {
        return false;
    }
    if (!api_.close(state_handle_))
    {
        release_failed_ = true;
    }
    end_ = Now();
    state_ = State::Released;
    SetEvent(released_);
    return true;
}

bool wup::detail::SuspendLease::Held() const
{
    // The clock counts too, because the watchdog may not have run yet.
    return state_ == State::Held && !expired_ && Now() < deadline_;
}

void wup::detail::SuspendLease::Watch()
{
    const HighPriority priority;
    // The limit counts from before the suspend call, not from when this thread got to run.
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    const auto now = Now();
    const auto left = now < deadline_ ? (deadline_ - now) * 1000 / static_cast<uint64_t>(frequency.QuadPart) : 0;
    WaitForSingleObject(wake_, static_cast<DWORD>(left));
    // While the suspend call is still running only its own thread may close the handle; it checks this flag next.
    expired_ = true;
    Close(State::Held);
}

LONG wup::detail::SuspendLease::Suspend(HANDLE process, uint32_t limit_ms)
{
    if (aborted_)
    {
        return Cancelled;
    }
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    deadline_ = Now() + static_cast<uint64_t>(limit_ms) * static_cast<uint64_t>(frequency.QuadPart) / 1000;
    auto status = api_.create_state(&state_handle_, process);
    if (status < 0)
    {
        return status;
    }
    start_ = Now();
    state_ = State::Activating;
    try
    {
        watchdog_ = std::thread(&SuspendLease::Watch, this);
    }
    catch (...)
    {
        Close(State::Activating);
        throw;
    }
    // This thread may have waited for the processor since the limit was set.
    status = aborted_ ? Cancelled : expired_ || Now() >= deadline_ ? LimitPassed : api_.suspend(state_handle_, process);
    if (status < 0)
    {
        Close(State::Activating);
        return status;
    }
    state_ = State::Held;
    if (aborted_ || !Held())
    {
        Release();
    }
    return status;
}

void wup::detail::SuspendLease::Release()
{
    if (state_ != State::Idle && !Close(State::Held))
    {
        WaitForSingleObject(released_, INFINITE);
    }
    SetEvent(wake_);
    if (watchdog_.joinable())
    {
        watchdog_.join();
    }
}

void wup::detail::SuspendLease::Abort()
{
    aborted_ = true;
    SetEvent(wake_);
}

wup::detail::ProcessMemoryLedger::ProcessMemoryLedger(const LedgerApi& api) : api_(api), lease_(api)
{
}

bool wup::detail::ProcessMemoryLedger::Walk(HANDLE process, WupLedgerSummary& summary, std::wstring& error)
{
    for (uint64_t address = 0; address < api_.maximum_address;)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (!api_.query_region(process, address, &info) || !info.RegionSize)
        {
            error = L"A memory region could not be queried.";
            return false;
        }
        if (!lease_.Held())
        {
            return false;
        }
        const auto start = reinterpret_cast<uint64_t>(info.BaseAddress);
        address = start + info.RegionSize;
        if (info.State == MEM_FREE)
        {
            continue;
        }
        const auto allocation = reinterpret_cast<uint64_t>(info.AllocationBase);
        regions_.allocations[allocation] += info.RegionSize;
        if (info.State == MEM_COMMIT)
        {
            LedgerRegion region;
            region.record = {start, info.RegionSize, allocation, allocation, 0, 0, info.Protect, info.Type, 0, 0};
            region.pages.resize(static_cast<size_t>(info.RegionSize / LedgerPage));
            regions_.items.push_back(std::move(region));
        }
    }
    // Every call into a suspended process is slow, so one query covers the pages of many regions.
    size_t count = 0;
    const auto query = [&]
    {
        const bool ok = !count || api_.query_pages(process, batch_.data(), static_cast<uint32_t>(count * sizeof(batch_[0])));
        for (size_t i = 0; i < count; ++i)
        {
            const auto attributes = batch_[i].VirtualAttributes;
            if (!ok || !attributes.Valid)
            {
                continue;
            }
            const bool shared = attributes.Shared;
            *batch_pages_[i] = static_cast<uint8_t>(ResidentPage | (shared ? 0 : PrivatePage));
            summary.visible_bytes += shared ? 0 : LedgerPage;
        }
        summary.failed_pages += ok ? 0 : count;
        count = 0;
        return lease_.Held();
    };
    for (auto& region : regions_.items)
    {
        for (size_t page = 0; page < region.pages.size(); ++page)
        {
            batch_[count].VirtualAddress = reinterpret_cast<void*>(region.record.address + page * LedgerPage);
            batch_[count].VirtualAttributes.Flags = 0;
            batch_pages_[count] = &region.pages[page];
            if (++count == WalkBatch && !query())
            {
                return false;
            }
        }
    }
    return query();
}

void wup::detail::ProcessMemoryLedger::FindStacks(LedgerReader& reader)
{
    for (auto& thread : threads_)
    {
        // The two fields are on different pages, and either one identifies the stack.
        bool absent = false;
        for (const auto offset : {TebDeallocationStack, TebStackLimit})
        {
            const auto address = reader.Get<uint64_t>(thread.teb + offset);
            const auto region = regions_.Find(address);
            const bool failed = reader.TakeFailure();
            if (failed && reader.failure_absent())
            {
                absent = true;
                continue;
            }
            if (!failed && address && region && region->record.type == MEM_PRIVATE)
            {
                thread.stack_allocation = region->record.allocation;
                break;
            }
            // The lowest stack pages can be reserved only; the allocation still starts at DeallocationStack.
            if (address && regions_.allocations.count(address))
            {
                thread.stack_allocation = address;
                break;
            }
        }
        thread.teb_absent = absent && !thread.stack_allocation;
    }
}

void wup::detail::ProcessMemoryLedger::MapNames(HANDLE process, WupLedgerSummary& summary)
{
    for (const auto& region : regions_.items)
    {
        const auto& record = region.record;
        const bool named = record.type == MEM_IMAGE ||
            (record.type == MEM_MAPPED &&
                std::any_of(region.pages.begin(), region.pages.end(), [](uint8_t page) { return page & PrivatePage; }));
        if (!named || (!mappings_.empty() && mappings_.back().address == record.allocation))
        {
            continue;
        }
        WupLedgerMapping mapping{record.allocation, regions_.AllocationBytes(record.allocation), {}};
        if (!api_.mapping(process, record.allocation, mapping.path, WUP_LEDGER_PATH))
        {
            mapping.path[0] = 0;
        }
        const std::wstring_view path(mapping.path);
        const std::wstring name(path.substr(path.find_last_of(L'\\') + 1));
        if (_wcsicmp(name.c_str(), L"coreclr.dll") == 0)
        {
            summary.coreclr_loaded = 1;
        }
        mappings_.push_back(mapping);
    }
}

void wup::detail::ProcessMemoryLedger::AddUnknown(const LedgerRegion& region)
{
    for (size_t page = 0; page < region.pages.size(); ++page)
    {
        const auto gap = LedgerPage - region.covered[page];
        if (!(region.pages[page] & PrivatePage) || !gap)
        {
            continue;
        }
        const auto address = region.record.address + page * LedgerPage;
        if (!unknown_.empty() && unknown_.back().address + unknown_.back().length == address &&
            unknown_.back().allocation == region.record.allocation)
        {
            unknown_.back().length += LedgerPage;
            unknown_.back().bytes += gap;
        }
        else
        {
            unknown_.push_back({address, LedgerPage, gap, region.record.allocation});
        }
    }
}

void wup::detail::ProcessMemoryLedger::Classify(
    const HeapLedger* heaps, uint64_t peb, const WupLedgerSummary& summary)
{
    std::map<uint64_t, uint64_t> stacks;
    std::map<uint64_t, uint64_t> environment; // start to end of TEB and PEB pages
    for (const auto& thread : threads_)
    {
        if (thread.stack_allocation)
        {
            stacks.emplace(thread.stack_allocation, thread.thread_id);
        }
        environment.emplace(thread.teb, thread.teb + TebBytes);
    }
    if (peb)
    {
        const auto page = peb & ~(LedgerPage - 1);
        environment.emplace(page, page + LedgerPage);
    }
    // Nothing in the TEB points at a CET shadow stack. Only its allocation has a guard page and read-only pages.
    struct Protection
    {
        bool guard = false;
        bool other = false;
    };
    std::map<uint64_t, Protection> protections;
    for (const auto& region : regions_.items)
    {
        if (region.record.type == MEM_PRIVATE)
        {
            auto& protection = protections[region.record.allocation];
            protection.guard |= (region.record.protection & PAGE_GUARD) != 0;
            protection.other |= (region.record.protection & 0xff) != PAGE_READONLY;
        }
    }
    for (const auto& region : regions_.items)
    {
        auto record = region.record;
        const auto protection = protections[record.allocation];
        bool split = false;
        if (record.type == MEM_IMAGE)
        {
            record.category = WupLedgerImage;
        }
        else if (record.type == MEM_MAPPED)
        {
            record.category = WupLedgerMapped;
        }
        else if (const auto stack = stacks.find(record.allocation); stack != stacks.end())
        {
            record.category = WupLedgerStack;
            record.owner = stack->second;
        }
        else if (heaps && heaps->claims.count(record.allocation))
        {
            record.category = WupLedgerHeap;
            record.owner = heaps->claims.at(record.allocation);
            AddUnknown(region);
        }
        else if (protection.guard && !protection.other)
        {
            record.category = WupLedgerShadowStack;
        }
        else if (summary.coreclr_loaded && regions_.AllocationBytes(record.allocation) >= ManagedReserve)
        {
            record.category = WupLedgerManaged;
        }
        else
        {
            record.category = heaps ? WupLedgerOther : WupLedgerPrivate;
            split = true;
        }
        // TEB and PEB pages sit in the middle of larger regions, so those regions become several records.
        const auto isEnvironment = [&](size_t page)
        {
            const auto address = record.address + page * LedgerPage;
            const auto next = environment.upper_bound(address);
            return split && next != environment.begin() && address < std::prev(next)->second;
        };
        for (size_t first = 0; first < region.pages.size();)
        {
            auto part = record;
            const bool teb = isEnvironment(first);
            auto end = first;
            while (end < region.pages.size() && (!split || isEnvironment(end) == teb))
            {
                part.resident_bytes += region.pages[end] & ResidentPage ? LedgerPage : 0;
                part.private_resident_bytes += region.pages[end] & PrivatePage ? LedgerPage : 0;
                ++end;
            }
            part.address = record.address + first * LedgerPage;
            part.bytes = (end - first) * LedgerPage;
            if (teb)
            {
                part.category = WupLedgerTeb;
            }
            output_.push_back(part);
            first = end;
        }
    }
}

void wup::detail::ProcessMemoryLedger::Capture(const WupLedgerRequest& request, WupLedgerSummary& summary)
{
    struct Resources
    {
        const LedgerApi& api;
        SuspendLease& lease;
        WupLedgerSummary& summary;
        HANDLE process;
        ~Resources()
        {
            lease.Release();
            summary.suspended_qpc = lease.suspended_qpc();
            summary.release_failed = lease.release_failed();
            if (process)
            {
                api.close(process);
            }
        }
    } target{api_, lease_, summary, api_.open(request.process.pid)};
    const auto fail = [&](const std::wstring& reason)
    {
        SetText(summary.reason, lease_.aborted() ? L"The memory capture was cancelled." : reason);
        summary.status = WupLedgerFailed;
    };
    if (!target.process)
    {
        return fail(L"The process could not be opened (error " + std::to_wstring(GetLastError()) + L").");
    }
    uint64_t counter = 0;
    if (!api_.counter(target.process, &request.process, &counter))
    {
        return fail(L"The process ended, its identity changed, or its memory counter is unavailable.");
    }
    // Everything that loads a DLL or a file happens before the target stops.
    std::wstring heapReason;
    HeapLayout layout{};
    bool haveLayout = false;
    const bool sameMachine = api_.same_machine(target.process) != FALSE;
    if (!sameMachine)
    {
        heapReason = L"The target has a different processor architecture from the profiler.";
    }
    else if (!request.ntdll_pdb)
    {
        heapReason = L"The ntdll symbols are not available.";
    }
    else
    {
        wchar_t text[WUP_LEDGER_TEXT]{};
        haveLayout = api_.layout(request.ntdll_pdb, &layout, text, WUP_LEDGER_TEXT) != FALSE;
        heapReason = text;
    }
    threads_.resize(MaximumThreads);
    threads_.resize(api_.threads(request.process.pid, threads_.data(), static_cast<uint32_t>(threads_.size())));
    regions_.items.reserve(65536);
    batch_.resize(WalkBatch);
    batch_pages_.resize(WalkBatch);
    LedgerReader reader(regions_, api_, target.process, request.copy_limit_bytes, [this] { return lease_.Held(); });

    std::optional<HighPriority> priority(std::in_place);
    FILETIME wall{};
    GetSystemTimePreciseAsFileTime(&wall);
    summary.start_filetime_100ns = (static_cast<uint64_t>(wall.dwHighDateTime) << 32) | wall.dwLowDateTime;
    summary.start_qpc = Now();
    if (const auto status = lease_.Suspend(target.process, request.suspend_limit_ms); status < 0)
    {
        if (status == LimitPassed)
        {
            return fail(L"The suspend limit passed before the process could be suspended.");
        }
        wchar_t code[16];
        swprintf_s(code, L"0x%08x", static_cast<uint32_t>(status));
        return fail(std::wstring(L"The process could not be suspended (") + code + L").");
    }
    // The counter and the page walk come before any read, because reading pages memory in.
    std::wstring error;
    const bool walked = api_.counter(target.process, &request.process, &summary.counter_before) &&
        Walk(target.process, summary, error) && api_.counter(target.process, &request.process, &summary.counter_after);
    summary.end_qpc = Now();
    if (!walked || !lease_.Held())
    {
        return fail(!error.empty() ? error :
                !lease_.Held()     ? L"The page walk exceeded the suspend limit." :
                                     L"The private working set counter could not be read.");
    }
    FindStacks(reader);
    auto otherAbsent = reader.absent(); // pages without heap structures
    const auto peb = api_.peb(target.process);
    std::unique_ptr<HeapLedger> heaps;
    if (haveLayout)
    {
        const auto ntdll = regions_.Find(api_.ntdll);
        if (!ntdll || ntdll->record.type != MEM_IMAGE || ntdll->record.allocation != api_.ntdll)
        {
            heapReason = L"The target uses a different ntdll.dll.";
        }
        else
        {
            heaps = std::make_unique<HeapLedger>(regions_, reader, layout, api_.ntdll);
            if (!heaps->Discover(peb))
            {
                heapReason = reader.over_limit() ? L"The heaps are larger than the copy limit." :
                    lease_.aborted()             ? L"The heap copy was cancelled." :
                    !lease_.Held()               ? L"The heap copy exceeded the suspend limit." :
                                                   L"The heap list could not be read.";
                heaps.reset();
            }
        }
    }
    const auto beforeTags = reader.absent();
    TagTables tags(regions_, reader);
    try
    {
        summary.tags_read = !sameMachine || !tags.Copy() ? 0 : tags.unsearched() ? 2 : 1;
    }
    catch (const std::exception&) // out of memory: the ledger is still good without tags
    {
        tags.tables.clear();
        tags.entries.clear();
        tags.sites.clear();
        tags.memory.clear();
    }
    otherAbsent += reader.absent() - beforeTags;
    reader.Seal();
    if (uint64_t after = 0; api_.counter(target.process, &request.process, &after))
    {
        summary.counter_after_reads = after;
    }
    lease_.Release();
    priority.reset();
    if (lease_.release_failed())
    {
        return fail(L"Windows did not confirm that the process was resumed.");
    }
    MapNames(target.process, summary);
    if (heaps)
    {
        heaps->Parse();
    }
    tag_tables_ = std::move(tags.tables);
    tag_entries_ = std::move(tags.entries);
    tag_sites_ = std::move(tags.sites);
    tag_memory_ = std::move(tags.memory);
    Classify(heaps.get(), peb, summary);
    const bool stacks = std::none_of(threads_.begin(), threads_.end(), [](const auto& thread) { return thread.teb_absent; });
    bool complete = heaps && !summary.failed_pages && stacks;
    if (heaps)
    {
        summary.heap_detail = 1;
        summary.block_count = heaps->block_count;
        for (const auto& heap : heaps->heaps)
        {
            if (heap.errors && complete)
            {
                heapReason = heap.first_error;
                complete = false;
            }
        }
        heaps_ = std::move(heaps->heaps);
        blocks_ = std::move(heaps->blocks);
    }
    summary.heap_bytes_copied = reader.copied();
    summary.heap_pages_absent = static_cast<uint32_t>(reader.absent() - otherAbsent);
    SetText(summary.heap_reason, heapReason);
    summary.status = complete ? WupLedgerComplete : WupLedgerPartial;
    if (summary.failed_pages)
    {
        SetText(summary.reason, L"Windows did not report the state of some pages.");
    }
    else if (!stacks)
    {
        SetText(summary.reason, L"The environment block of a thread is outside the working set, so its stack is not identified.");
    }
}

bool wup::detail::ProcessMemoryLedger::Read(
    uint32_t kind, const void*& records, uint64_t& count, uint32_t& size) const
{
    const auto set = [&](const auto& items)
    {
        records = items.data();
        count = items.size();
        size = sizeof(items[0]);
        return true;
    };
    switch (kind)
    {
    case WupLedgerRegions:
        return set(output_);
    case WupLedgerHeaps:
        return set(heaps_);
    case WupLedgerBlocks:
        return set(blocks_);
    case WupLedgerThreads:
        return set(threads_);
    case WupLedgerMappings:
        return set(mappings_);
    case WupLedgerUnknown:
        return set(unknown_);
    case WupLedgerTagTables:
        return set(tag_tables_);
    case WupLedgerTagEntries:
        return set(tag_entries_);
    case WupLedgerTagSites:
        return set(tag_sites_);
    case WupLedgerTagMemories:
        return set(tag_memory_);
    default:
        return false;
    }
}

#ifdef WUP_LEDGER_TESTS
// Only in the test build: replaces Windows for the ledgers created after this call. Null restores Windows.
extern "C" __declspec(dllexport) uint32_t WupLedgerTestUse(const LedgerApi* api, uint32_t size) noexcept
{
    if (api && size != sizeof(*api))
    {
        return WUP_E_INVALIDARG;
    }
    g_useTestApi = api != nullptr;
    if (api)
    {
        g_testApi = *api;
    }
    return WUP_S_OK;
}
#endif

uint32_t WupLedgerCreate(void** ledger) noexcept
{
    if (!ledger)
    {
        return WUP_E_INVALIDARG;
    }
    *ledger = nullptr;
    try
    {
        *ledger = new wup::detail::ProcessMemoryLedger(Api());
        return WUP_S_OK;
    }
    catch (const std::exception&)
    {
        return static_cast<uint32_t>(E_OUTOFMEMORY);
    }
}

uint32_t WupLedgerCapture(
    void* ledger, const WupLedgerRequest* request, WupLedgerSummary* output, uint32_t output_size) noexcept
{
    const auto target = static_cast<wup::detail::ProcessMemoryLedger*>(ledger);
    if (!target || !request || !output || output_size < sizeof(*output) || request->size != sizeof(*request) ||
        request->version != WUP_LEDGER_VERSION || request->reserved || request->process.reserved ||
        !request->process.pid || !request->process.creation_filetime_100ns || !request->suspend_limit_ms ||
        request->suspend_limit_ms > 10'000 || request->process.pid == GetCurrentProcessId() ||
        target->used.exchange(true))
    {
        return WUP_E_INVALIDARG;
    }
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    WupLedgerSummary summary{};
    summary.size = sizeof(summary);
    summary.version = WUP_LEDGER_VERSION;
    summary.process = request->process;
    summary.qpc_frequency = static_cast<uint64_t>(frequency.QuadPart);
    summary.counter_before = summary.counter_after = summary.counter_after_reads = UINT64_MAX;
    try
    {
        target->Capture(*request, summary);
    }
    catch (const std::exception&)
    {
        summary.status = WupLedgerFailed;
        wcscpy_s(summary.reason, L"The profiler ran out of memory during the memory capture.");
    }
    *output = summary;
    return WUP_S_OK;
}

void WupLedgerAbort(void* ledger) noexcept
{
    if (ledger)
    {
        static_cast<wup::detail::ProcessMemoryLedger*>(ledger)->Abort();
    }
}

uint32_t WupLedgerRead(
    void* ledger, uint32_t kind, const void** records, uint64_t* count, uint32_t* record_size) noexcept
{
    return ledger && records && count && record_size &&
            static_cast<wup::detail::ProcessMemoryLedger*>(ledger)->Read(kind, *records, *count, *record_size) ?
        WUP_S_OK :
        WUP_E_INVALIDARG;
}

void WupLedgerClose(void* ledger) noexcept
{
    delete static_cast<wup::detail::ProcessMemoryLedger*>(ledger);
}
