#pragma once
#include "HeapLayout.h"
#include "ProcessMemoryLedgerApi.h"
#include <array>
#include <functional>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace wup::detail
{
constexpr uint64_t LedgerPage = 4096;
constexpr uint8_t PrivatePage = 1;
constexpr uint8_t ResidentPage = 2;

struct LedgerRegion
{
    WupLedgerRegion record{};
    std::vector<uint8_t> pages;
    std::vector<uint16_t> covered; // heap regions only: bytes of each page that already have an owner
    std::vector<uint16_t> reached; // heap regions only: where the last owned range of each page ends
    std::vector<uint8_t> copy; // only the pages that were resident at the walk
    std::vector<uint32_t> slots; // once copied: 1 + the position of each page in copy, 0 if it is not there
};

class LedgerRegions
{
public:
    std::vector<LedgerRegion> items; // ascending addresses
    std::map<uint64_t, uint64_t> allocations; // base to reserved and committed bytes
    LedgerRegion* Find(uint64_t address);
    uint64_t AllocationBytes(uint64_t base) const;
};

// Reads go to the target only until Seal; after that every byte comes from the copies. Reading a page that is not resident would
// bring it into the working set and make the next walk larger, so such pages are not read.
class LedgerReader
{
public:
    LedgerReader(
        LedgerRegions& regions, const LedgerApi& api, HANDLE process, uint64_t limit, std::function<bool()> held);
    bool Copy(LedgerRegion& region);
    bool Read(uint64_t address, void* output, size_t bytes);
    // Leaves zeros for pages that are not resident and adds their number to absent.
    bool ReadResident(uint64_t address, void* output, size_t bytes, uint64_t& absent);
    // Whether Read may read all of these bytes.
    bool Allowed(uint64_t address, size_t bytes);
    static uint64_t ResidentBytes(const LedgerRegion& region);
    // Returns zero and remembers the failure, so a parser can read a whole record and then check once.
    template <typename T>
    T Get(uint64_t address)
    {
        T value{};
        if (!Read(address, &value, sizeof(value)))
        {
            failed_ = true;
            value = {};
        }
        return value;
    }
    bool TakeFailure();
    // Whether the failure that TakeFailure returned last was a page that is not resident.
    bool failure_absent() const { return taken_absent_; }
    // Pages that were needed but are not resident.
    size_t absent() const { return absent_.size(); }
    void Seal() { sealed_ = true; }
    bool stopped() const { return stopped_; }
    // For long work between reads. False once the suspension is over.
    bool Continue()
    {
        stopped_ = stopped_ || (!sealed_ && !held_());
        return !stopped_;
    }
    bool over_limit() const { return over_limit_; }
    uint64_t copied() const { return copied_; }

private:
    bool Remote(uint64_t address, void* output, size_t bytes);
    LedgerRegions& regions_;
    const LedgerApi& api_;
    HANDLE process_;
    uint64_t limit_;
    uint64_t copied_ = 0;
    std::function<bool()> held_;
    std::unordered_map<uint64_t, std::vector<uint8_t>> pages_;
    std::unordered_set<uint64_t> absent_;
    bool failed_ = false;
    bool failed_absent_ = false;
    bool taken_absent_ = false;
    bool sealed_ = false;
    bool stopped_ = false;
    bool over_limit_ = false;
};

class HeapLedger
{
public:
    static constexpr uint64_t MaximumBlocks = 2'000'000;
    HeapLedger(LedgerRegions& regions, LedgerReader& reader, const HeapLayout& layout, uint64_t ntdll);
    // Runs while the target is suspended: finds the heaps and copies what Parse needs.
    bool Discover(uint64_t peb);
    void Parse();
    std::vector<WupLedgerHeapRecord> heaps;
    std::vector<WupLedgerBlock> blocks;
    uint64_t block_count = 0;
    std::map<uint64_t, uint64_t> claims; // allocation base to the first heap found in it

private:
    struct Large
    {
        uint64_t start;
        uint64_t header;
        uint64_t requested;
        uint64_t end;
        uint32_t backend;
    };
    struct NtSegment
    {
        uint64_t base;
        uint64_t first;
        uint64_t last;
        std::map<uint64_t, uint64_t> uncommitted;
    };
    struct SegmentContext
    {
        uint32_t shift;
        uint32_t first;
        std::vector<uint64_t> segments;
    };
    struct Heap
    {
        WupLedgerHeapRecord record{};
        uint64_t metadata_end = 0;
        uint64_t encoding = 0;
        std::array<uint64_t, 3> internal{};
        bool encoded = false;
        std::vector<NtSegment> nt;
        std::vector<SegmentContext> contexts;
        std::vector<Large> large;
    };
    struct Entry
    {
        uint64_t bytes;
        uint16_t size;
        uint8_t flags;
        uint8_t unused;
        bool valid;
    };
    bool Claim(const Heap& heap, uint64_t address, bool copy);
    bool Fits(uint64_t start, uint64_t end);
    void Confine(uint64_t address);
    std::vector<uint64_t> Links(Heap& heap, uint64_t head, const wchar_t* text);
    void DiscoverNt(Heap& heap);
    void DiscoverSegment(Heap& heap);
    void ParseNt(Heap& heap);
    bool ParseNtLfh(Heap& heap, uint64_t entry, uint64_t bytes);
    void ParseSegment(Heap& heap);
    void ParseLfh(Heap& heap, uint64_t start, uint64_t end);
    void ParseVs(Heap& heap, uint64_t start, uint64_t end);
    Entry Decode(const Heap& heap, uint64_t address);
    void Cover(Heap& heap, uint64_t start, uint64_t end, uint32_t split);
    void Block(Heap& heap, uint64_t start, uint64_t header, uint64_t requested, uint64_t end, uint32_t backend,
        bool sizeUnknown = false);
    void Error(Heap& heap, const wchar_t* text, uint64_t address);
    uint64_t Bits(uint64_t address, const BitField& field);
    uint64_t Unused(uint64_t end, bool& unknown);
    LedgerRegions& regions_;
    LedgerReader& reader_;
    const HeapLayout& layout_;
    uint64_t ntdll_;
    uint64_t allocation_ = 0; // the allocation being parsed
    uint64_t heap_key_ = 0;
    uint64_t lfh_key_ = 0;
    uint32_t nt_lfh_key_ = 0;
    std::vector<Heap> found_;
    std::vector<uint64_t> copies_;
};
}
