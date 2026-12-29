#pragma once
#include "TagTables.h"
#include <atomic>
#include <string>
#include <thread>

namespace wup::detail
{
// Owns one suspension. Closing the state handle is what resumes the target, so exactly one thread closes it.
class SuspendLease
{
public:
    explicit SuspendLease(const LedgerApi& api);
    ~SuspendLease();
    SuspendLease(const SuspendLease&) = delete;
    SuspendLease& operator=(const SuspendLease&) = delete;
    // The limit counts from entry. No suspend call is made after an abort or once the limit has passed.
    LONG Suspend(HANDLE process, uint32_t limit_ms);
    bool Held() const;
    // Returns only after the state handle is closed.
    void Release();
    void Abort();
    bool aborted() const { return aborted_; }
    bool release_failed() const { return release_failed_; }
    uint64_t suspended_qpc() const { return end_ - start_; }

private:
    enum class State
    {
        Idle,
        Activating,
        Held,
        Releasing,
        Released
    };
    void Watch();
    bool Close(State from);
    const LedgerApi& api_;
    std::atomic<State> state_{State::Idle};
    std::atomic<bool> aborted_{false};
    std::atomic<bool> expired_{false};
    std::atomic<bool> release_failed_{false};
    std::atomic<uint64_t> start_{0};
    std::atomic<uint64_t> end_{0};
    std::atomic<uint64_t> deadline_{0};
    HANDLE state_handle_ = nullptr;
    HANDLE wake_ = nullptr;
    HANDLE released_ = nullptr;
    std::thread watchdog_;
};

class ProcessMemoryLedger
{
public:
    explicit ProcessMemoryLedger(const LedgerApi& api);
    void Capture(const WupLedgerRequest& request, WupLedgerSummary& summary);
    void Abort() { lease_.Abort(); }
    bool Read(uint32_t kind, const void*& records, uint64_t& count, uint32_t& size) const;
    std::atomic<bool> used{false};

private:
    bool Walk(HANDLE process, WupLedgerSummary& summary, std::wstring& error);
    void FindStacks(LedgerReader& reader);
    void MapNames(HANDLE process, WupLedgerSummary& summary);
    void Classify(const HeapLedger* heaps, uint64_t peb, const WupLedgerSummary& summary);
    void AddUnknown(const LedgerRegion& region);
    const LedgerApi& api_;
    SuspendLease lease_;
    LedgerRegions regions_;
    std::vector<PSAPI_WORKING_SET_EX_INFORMATION> batch_;
    std::vector<uint8_t*> batch_pages_;
    std::vector<WupLedgerRegion> output_;
    std::vector<WupLedgerHeapRecord> heaps_;
    std::vector<WupLedgerBlock> blocks_;
    std::vector<WupLedgerThread> threads_;
    std::vector<WupLedgerMapping> mappings_;
    std::vector<WupLedgerUnknownRange> unknown_;
    std::vector<WupLedgerTagTable> tag_tables_;
    std::vector<WupLedgerTagEntry> tag_entries_;
    std::vector<WupLedgerTagSite> tag_sites_;
    std::vector<WupLedgerTagMemory> tag_memory_;
};
}
