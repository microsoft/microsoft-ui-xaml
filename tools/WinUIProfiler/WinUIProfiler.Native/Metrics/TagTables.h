#pragma once
#include "HeapLedger.h"
#include <unordered_map>

namespace wup::detail
{
// Copies the allocation tag tables (format version 1) that modules of the target export as AllocationTagTableV1.
// A module without the export has no tags. Matching tags to memory happens later, outside the suspension.
class TagTables
{
public:
    TagTables(LedgerRegions& regions, LedgerReader& reader);
    // Runs while the target is suspended. False when the time or copy limit ended the search early.
    bool Copy();
    // A module may have a table that was not found, because its pages are outside the working set.
    bool unsearched() const { return unsearched_; }
    std::vector<WupLedgerTagTable> tables;
    std::vector<WupLedgerTagEntry> entries;
    std::vector<WupLedgerTagSite> sites;
    std::vector<WupLedgerTagMemory> memory;

private:
    uint64_t FindExport(uint64_t module, uint64_t mapped);
    uint64_t FindHeader(uint64_t module, size_t firstRegion);
    void CopyTable(uint64_t module, uint64_t address, uint64_t moduleEnd);
    bool CopyArray(uint64_t address, uint64_t bytes, std::vector<uint8_t>& output, uint64_t& absent);
    LedgerRegions& regions_;
    LedgerReader& reader_;
    uint64_t copied_ = 0;
    bool unsearched_ = false;
};
}