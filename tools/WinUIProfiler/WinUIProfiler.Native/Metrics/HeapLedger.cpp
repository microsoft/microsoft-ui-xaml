#include "HeapLedger.h"
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <unordered_set>

namespace
{
using namespace wup::detail;
constexpr uint32_t NtHeapSegment = 0xffeeffee;
constexpr uint32_t NtHeapSignature = 0xeeffeeff;
constexpr uint32_t SegmentHeapSignature = 0xddeeddee;
constexpr uint32_t NtLfhSignature = 0xf0e0d0c0;
constexpr uint64_t SegmentHeapReserve = 16 * 1024 * 1024;
constexpr size_t MaximumListLength = 1'000'000;
constexpr uint8_t EntryBusy = 1;
constexpr uint8_t EntryInternal = 8;

// Whole RangeFlags values at the first page of a range. Anything else stays unknown.
enum RangeKind : uint8_t
{
    RangeFree = 0x02,
    RangeBlock = 0x03,
    RangeInternal = 0x07,
    RangeLfh = 0x0B,
    RangeVs = 0x0F
};

uint64_t PageOf(uint64_t address)
{
    return address & ~(LedgerPage - 1);
}

bool Readable(uint32_t protection)
{
    // Reading a guard page from outside would remove the guard.
    return !(protection & (PAGE_GUARD | PAGE_NOACCESS)) && (protection & 0xff) != PAGE_EXECUTE;
}

uint64_t Mask(uint32_t width)
{
    return width >= 64 ? UINT64_MAX : (1ull << width) - 1;
}

}

wup::detail::LedgerRegion* wup::detail::LedgerRegions::Find(uint64_t address)
{
    auto next = std::upper_bound(items.begin(), items.end(), address,
        [](uint64_t value, const LedgerRegion& region) { return value < region.record.address; });
    if (next == items.begin())
    {
        return nullptr;
    }
    --next;
    return address - next->record.address < next->record.bytes ? &*next : nullptr;
}

uint64_t wup::detail::LedgerRegions::AllocationBytes(uint64_t base) const
{
    const auto found = allocations.find(base);
    return found == allocations.end() ? 0 : found->second;
}

wup::detail::LedgerReader::LedgerReader(
    LedgerRegions& regions, const LedgerApi& api, HANDLE process, uint64_t limit, std::function<bool()> held)
    : regions_(regions), api_(api), process_(process), limit_(limit), held_(std::move(held))
{
}

bool wup::detail::LedgerReader::TakeFailure()
{
    const bool failed = failed_;
    taken_absent_ = failed && failed_absent_;
    failed_ = failed_absent_ = false;
    return failed;
}

bool wup::detail::LedgerReader::Remote(uint64_t address, void* output, size_t bytes)
{
    if (sealed_ || stopped_)
    {
        return false;
    }
    if (bytes > limit_ - copied_)
    {
        over_limit_ = stopped_ = true;
        return false;
    }
    SIZE_T read = 0;
    const bool ok = api_.read(process_, address, output, bytes, &read) && read == bytes;
    copied_ += ok ? bytes : 0;
    // The target may have been running for part of the read, so data from a lost suspension is not used.
    if (!held_())
    {
        stopped_ = true;
        return false;
    }
    return ok;
}

uint64_t wup::detail::LedgerReader::ResidentBytes(const LedgerRegion& region)
{
    return LedgerPage * static_cast<uint64_t>(std::count_if(region.pages.begin(), region.pages.end(),
        [](uint8_t page) { return (page & ResidentPage) != 0; }));
}

bool wup::detail::LedgerReader::Copy(LedgerRegion& region)
{
    if (!region.slots.empty() || !Readable(region.record.protection))
    {
        return !stopped_;
    }
    const auto total = ResidentBytes(region);
    if (total > limit_ - copied_)
    {
        over_limit_ = stopped_ = true;
        return false;
    }
    region.copy.resize(static_cast<size_t>(total));
    region.slots.resize(region.pages.size());
    constexpr size_t part = 1024 * 1024 / LedgerPage;
    size_t slot = 0;
    for (size_t page = 0; page < region.pages.size() && !stopped_;)
    {
        size_t count = 0;
        while (count < part && page + count < region.pages.size() && (region.pages[page + count] & ResidentPage))
        {
            ++count;
        }
        if (!count)
        {
            ++page;
            continue;
        }
        const auto target = region.copy.data() + slot * LedgerPage;
        const bool whole = Remote(region.record.address + page * LedgerPage, target, count * LedgerPage);
        for (size_t i = 0; i < count && !stopped_; ++i)
        {
            if (whole || Remote(region.record.address + (page + i) * LedgerPage, target + i * LedgerPage, LedgerPage))
            {
                region.slots[page + i] = static_cast<uint32_t>(slot + i + 1);
            }
        }
        slot += count;
        page += count;
    }
    return !stopped_;
}

bool wup::detail::LedgerReader::Allowed(uint64_t address, size_t bytes)
{
    for (auto page = PageOf(address); page < address + bytes; page += LedgerPage)
    {
        const auto region = regions_.Find(page);
        if (!region)
        {
            return false;
        }
        // Image pages too: Windows can have made one private and then read-only, such as an import table.
        if (!(region->pages[static_cast<size_t>((page - region->record.address) / LedgerPage)] & ResidentPage))
        {
            return false;
        }
    }
    return true;
}

bool wup::detail::LedgerReader::ReadResident(uint64_t address, void* output, size_t bytes, uint64_t& absent)
{
    auto target = static_cast<uint8_t*>(output);
    while (bytes)
    {
        const auto take = (std::min)(bytes, static_cast<size_t>(LedgerPage - (address & (LedgerPage - 1))));
        if (!Allowed(address, take))
        {
            std::memset(target, 0, take);
            ++absent;
        }
        else if (!Read(address, target, take))
        {
            return false;
        }
        address += take;
        target += take;
        bytes -= take;
    }
    return true;
}

bool wup::detail::LedgerReader::Read(uint64_t address, void* output, size_t bytes)
{
    // Data read earlier is no use either once the suspension is lost, and a list walk must notice and end.
    if (!sealed_ && !held_())
    {
        stopped_ = true;
        return false;
    }
    auto target = static_cast<uint8_t*>(output);
    while (bytes)
    {
        const auto take = (std::min)(bytes, static_cast<size_t>(LedgerPage - (address & (LedgerPage - 1))));
        const auto region = regions_.Find(address);
        if (!region || !Readable(region->record.protection))
        {
            return false;
        }
        const auto page = PageOf(address);
        if (!Allowed(page, LedgerPage))
        {
            absent_.insert(page);
            failed_absent_ = true;
            return false;
        }
        const auto offset = static_cast<size_t>(address - page);
        const auto index = static_cast<size_t>((page - region->record.address) / LedgerPage);
        if (!region->slots.empty() && (region->pages[index] & ResidentPage))
        {
            const auto slot = region->slots[index];
            if (!slot)
            {
                return false;
            }
            std::memcpy(target, region->copy.data() + (slot - 1) * LedgerPage + offset, take);
        }
        else
        {
            auto cached = pages_.find(page);
            if (cached == pages_.end())
            {
                std::vector<uint8_t> data(LedgerPage);
                if (!Remote(page, data.data(), data.size()))
                {
                    return false;
                }
                cached = pages_.emplace(page, std::move(data)).first;
            }
            std::memcpy(target, cached->second.data() + offset, take);
        }
        address += take;
        target += take;
        bytes -= take;
    }
    return true;
}

wup::detail::HeapLedger::HeapLedger(
    LedgerRegions& regions, LedgerReader& reader, const HeapLayout& layout, uint64_t ntdll)
    : regions_(regions), reader_(reader), layout_(layout), ntdll_(ntdll)
{
}

uint64_t wup::detail::HeapLedger::Bits(uint64_t address, const BitField& field)
{
    // Every field used here ends inside the 8 bytes that hold its first byte.
    const auto start = field.offset & ~7u;
    const auto shift = (field.offset - start) * 8 + field.bit;
    return (reader_.Get<uint64_t>(address + start) >> shift) & Mask(field.width);
}

void wup::detail::HeapLedger::Error(Heap& heap, const wchar_t* text, uint64_t address)
{
    if (!heap.record.errors++)
    {
        _snwprintf_s(heap.record.first_error, _TRUNCATE, L"%ls at 0x%llx",
            reader_.failure_absent() ? L"Heap data outside the working set" : text, address);
    }
}

bool wup::detail::HeapLedger::Claim(const Heap& heap, uint64_t address, bool copy)
{
    const auto region = regions_.Find(address);
    if (!region || region->record.type != MEM_PRIVATE)
    {
        return false;
    }
    // Several segment heaps can share one allocation. Cover keeps their bytes apart.
    claims.emplace(region->record.allocation, heap.record.address);
    if (copy)
    {
        copies_.push_back(region->record.allocation);
    }
    return true;
}

// Whether a range of address space lies in the allocation it starts in. Free space after the allocation is not part of it.
bool wup::detail::HeapLedger::Fits(uint64_t start, uint64_t end)
{
    const auto region = regions_.Find(start);
    if (!region || end <= start)
    {
        return false;
    }
    const auto base = region->record.allocation;
    return end - base <= regions_.AllocationBytes(base);
}

void wup::detail::HeapLedger::Confine(uint64_t address)
{
    const auto region = regions_.Find(address);
    allocation_ = region ? region->record.allocation : 0;
}

wup::detail::HeapLedger::Entry wup::detail::HeapLedger::Decode(const Heap& heap, uint64_t address)
{
    auto value = reader_.Get<uint64_t>(address + layout_.entry_size);
    if (heap.encoded)
    {
        value ^= heap.encoding;
    }
    uint8_t bytes[8];
    std::memcpy(bytes, &value, sizeof(bytes));
    Entry entry{};
    entry.size = static_cast<uint16_t>(value);
    entry.bytes = static_cast<uint64_t>(entry.size) * layout_.entry_bytes;
    entry.flags = bytes[layout_.entry_flags - layout_.entry_size];
    entry.unused = bytes[layout_.entry_unused - layout_.entry_size];
    entry.valid = !reader_.TakeFailure() &&
        (!heap.encoded || static_cast<uint8_t>(bytes[0] ^ bytes[1] ^ bytes[2]) == bytes[3]);
    return entry;
}

// The items of a doubly linked list. When a page with a link is not resident, the rest is found from the other end.
std::vector<uint64_t> wup::detail::HeapLedger::Links(Heap& heap, uint64_t head, const wchar_t* text)
{
    std::vector<uint64_t> links;
    std::unordered_set<uint64_t> seen;
    for (const auto next : {offsetof(LIST_ENTRY, Flink), offsetof(LIST_ENTRY, Blink)})
    {
        auto item = head;
        for (;;)
        {
            const auto link = reader_.Get<uint64_t>(item + next);
            if (reader_.TakeFailure())
            {
                Error(heap, text, item);
                break;
            }
            if (link == head)
            {
                return links;
            }
            if (!link || links.size() == MaximumListLength || !seen.insert(link).second)
            {
                if (next == offsetof(LIST_ENTRY, Flink))
                {
                    Error(heap, text, item);
                }
                return links;
            }
            links.push_back(link);
            item = link;
        }
        if (!reader_.failure_absent())
        {
            break;
        }
    }
    return links;
}

void wup::detail::HeapLedger::DiscoverNt(Heap& heap)
{
    const auto base = heap.record.address;
    heap.encoded = reader_.Get<uint32_t>(base + layout_.nt_encode_mask) != 0;
    heap.encoding = reader_.Get<uint64_t>(base + layout_.nt_encoding + layout_.entry_size);
    heap.internal = {reader_.Get<uint64_t>(base + layout_.nt_front_end),
        reader_.Get<uint64_t>(base + layout_.nt_blocks_index), reader_.Get<uint64_t>(base + layout_.nt_usage_data)};
    if (reader_.TakeFailure())
    {
        Error(heap, L"Unreadable heap header", base);
    }
    Claim(heap, base, true);
    for (const auto link : Links(heap, base + layout_.nt_segments, L"Invalid heap segment"))
    {
        const auto address = link - layout_.segment_link;
        NtSegment segment{reader_.Get<uint64_t>(address + layout_.segment_base),
            reader_.Get<uint64_t>(address + layout_.segment_first),
            reader_.Get<uint64_t>(address + layout_.segment_last), {}};
        const bool failed = reader_.TakeFailure();
        if (failed && reader_.failure_absent())
        {
            Error(heap, L"Invalid heap segment", address);
            Claim(heap, address, false);
            continue;
        }
        if (failed || heap.nt.size() == 4096 || segment.first < segment.base ||
            segment.last < segment.first || !Fits(segment.base, segment.last) || !Claim(heap, segment.base, true))
        {
            Error(heap, L"Invalid heap segment", address);
            break;
        }
        const auto ranges = address + layout_.segment_ucrs;
        for (auto item = reader_.Get<uint64_t>(ranges); item != ranges; item = reader_.Get<uint64_t>(item))
        {
            const auto descriptor = item - layout_.ucr_link;
            const auto start = reader_.Get<uint64_t>(descriptor + layout_.ucr_address);
            const auto bytes = reader_.Get<uint64_t>(descriptor + layout_.ucr_size);
            // A range that has been committed completely stays in the list with no bytes.
            if (reader_.TakeFailure() || !item || bytes > UINT64_MAX - start ||
                segment.uncommitted.size() == MaximumListLength || !segment.uncommitted.emplace(start, bytes).second)
            {
                Error(heap, L"Invalid uncommitted range", descriptor);
                break;
            }
        }
        heap.nt.push_back(std::move(segment));
    }
    for (const auto link : Links(heap, base + layout_.nt_large, L"Invalid large block list"))
    {
        const auto start = link - layout_.virtual_link;
        const auto header = static_cast<uint64_t>(layout_.virtual_busy) + layout_.entry_bytes;
        const auto commit = reader_.Get<uint64_t>(start + layout_.virtual_commit);
        const bool failed = reader_.TakeFailure();
        const bool absent = failed && reader_.failure_absent();
        if ((failed && !absent) || !Claim(heap, start, false))
        {
            Error(heap, L"Invalid large block list", start);
            break;
        }
        if (absent)
        {
            Error(heap, L"Invalid large block", start);
            continue;
        }
        // Size holds the committed bytes that were not requested, including the header.
        const auto entry = Decode(heap, start + layout_.virtual_busy);
        if (!entry.valid || !(entry.flags & EntryBusy) || entry.size < header || entry.size > commit ||
            !Fits(start, start + commit) || !regions_.Find(start + commit - 1))
        {
            Error(heap, L"Invalid large block", start);
            continue;
        }
        heap.large.push_back({start, header, commit - entry.size, start + commit, WupLedgerNtLarge});
    }
}

void wup::detail::HeapLedger::DiscoverSegment(Heap& heap)
{
    const auto base = heap.record.address;
    const auto allocated = reader_.Get<uint64_t>(base + layout_.sh_allocated);
    heap.metadata_end = reader_.Get<uint64_t>(base + layout_.sh_uncommitted);
    if (reader_.TakeFailure() || !Claim(heap, base, true) || heap.metadata_end < base ||
        heap.metadata_end - base > SegmentHeapReserve ||
        (heap.metadata_end != base && !Fits(base, heap.metadata_end)))
    {
        Error(heap, L"Invalid heap metadata range", base);
        heap.metadata_end = 0;
    }
    if (allocated)
    {
        Claim(heap, allocated, true);
    }
    for (uint32_t i = 0; i < layout_.context_count; ++i)
    {
        const auto address = base + layout_.sh_contexts + static_cast<uint64_t>(i) * layout_.context_bytes;
        SegmentContext context{reader_.Get<uint8_t>(address + layout_.context_unit_shift),
            reader_.Get<uint8_t>(address + layout_.context_first), {}};
        const auto list = address + layout_.context_segments;
        if (reader_.TakeFailure() || context.shift < 12 || context.shift > 24)
        {
            Error(heap, L"Invalid segment context", address);
            continue;
        }
        for (const auto link : Links(heap, list, L"Invalid page segment"))
        {
            const auto segment = link - layout_.page_segment_link;
            if (!Fits(segment, segment + (static_cast<uint64_t>(layout_.range_count) << context.shift)) ||
                !Claim(heap, segment, true))
            {
                Error(heap, L"Invalid page segment", segment);
                break;
            }
            context.segments.push_back(segment);
        }
        heap.contexts.push_back(std::move(context));
    }
    const auto tree = base + layout_.sh_large;
    auto root = reader_.Get<uint64_t>(tree + layout_.tree_root);
    const bool encoded = reader_.Get<uint64_t>(tree + layout_.tree_min) & 1;
    if (encoded && root)
    {
        root ^= tree;
    }
    std::vector<uint64_t> pending{root};
    std::unordered_set<uint64_t> seen;
    while (!pending.empty())
    {
        const auto node = pending.back();
        pending.pop_back();
        if (!node)
        {
            continue;
        }
        const auto left = reader_.Get<uint64_t>(node + layout_.node_left);
        const auto right = reader_.Get<uint64_t>(node + layout_.node_right);
        const auto data = node - layout_.large_node;
        const auto address = reader_.Get<uint64_t>(data + layout_.large_address) & ~Mask(layout_.large_unused.width);
        const auto unused = Bits(data, layout_.large_unused);
        const auto bytes = Bits(data, layout_.large_pages) * LedgerPage;
        const bool failed = reader_.TakeFailure();
        if (failed && reader_.failure_absent())
        {
            // Only this node and what is below it are lost.
            Error(heap, L"Invalid large block tree", node);
            continue;
        }
        if (failed || !seen.insert(node).second || seen.size() == MaximumListLength)
        {
            Error(heap, L"Invalid large block tree", node);
            break;
        }
        for (const auto child : {left, right})
        {
            pending.push_back(encoded && child ? child ^ node : child);
        }
        Claim(heap, data, true);
        if (!bytes || unused > bytes || !Fits(address, address + bytes) || !regions_.Find(address + bytes - 1) ||
            !Claim(heap, address, false))
        {
            Error(heap, L"Invalid large block", data);
            continue;
        }
        heap.large.push_back({address, 0, bytes - unused, address + bytes, WupLedgerLarge});
    }
    reader_.TakeFailure();
}

bool wup::detail::HeapLedger::Discover(uint64_t peb)
{
    std::map<uint64_t, bool> addresses; // heap to whether it is a segment heap
    const auto kind = [&](uint64_t address)
    {
        const bool segment = reader_.Get<uint32_t>(address + layout_.sh_signature) == SegmentHeapSignature;
        const bool nt = !segment && reader_.Get<uint32_t>(address + layout_.nt_segment_signature) == NtHeapSegment &&
            reader_.Get<uint64_t>(address + layout_.nt_heap_pointer) == address &&
            reader_.Get<uint32_t>(address + layout_.nt_signature) == NtHeapSignature;
        return reader_.TakeFailure() ? 0 : segment ? 2 : nt ? 1 : 0;
    };
    const auto count = reader_.Get<uint32_t>(peb + layout_.peb_heap_count);
    const auto list = reader_.Get<uint64_t>(peb + layout_.peb_heaps);
    if (reader_.TakeFailure() || !count || count > 65536)
    {
        return false;
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        const auto address = reader_.Get<uint64_t>(list + i * sizeof(uint64_t));
        if (reader_.TakeFailure())
        {
            return false;
        }
        const auto found = kind(address);
        if (found)
        {
            addresses.emplace(address, found == 2);
            continue;
        }
        Heap unknown;
        unknown.record.address = address;
        Error(unknown, L"Unknown heap format", address);
        Claim(unknown, address, false); // still heap memory, although nothing describes its layout
        found_.push_back(std::move(unknown));
    }
    // Some heaps are not in the PEB list. Segment heaps can also share one allocation at 1 MB steps.
    for (const auto& region : regions_.items)
    {
        const auto protection = region.record.protection;
        if (region.record.type != MEM_PRIVATE || (protection != PAGE_READWRITE && protection != PAGE_EXECUTE_READWRITE))
        {
            continue;
        }
        if (region.record.address == region.record.allocation && (region.pages[0] & ResidentPage))
        {
            if (const auto found = kind(region.record.address))
            {
                addresses.emplace(region.record.address, found == 2);
            }
        }
        constexpr uint64_t step = 0x100000;
        const auto end = region.record.address + region.record.bytes;
        for (auto address = (region.record.address + step - 1) & ~(step - 1); address < end; address += step)
        {
            // A heap that is in use has its first page resident; skipping others avoids reading pages in.
            if (!(region.pages[static_cast<size_t>((address - region.record.address) / LedgerPage)] & ResidentPage))
            {
                continue;
            }
            const bool signature = reader_.Get<uint32_t>(address + layout_.sh_signature) == SegmentHeapSignature;
            const auto metadata = reader_.Get<uint64_t>(address + layout_.sh_uncommitted) - address;
            if (!reader_.TakeFailure() && signature && metadata < SegmentHeapReserve)
            {
                addresses.emplace(address, true);
            }
        }
        if (reader_.stopped())
        {
            return false;
        }
    }
    nt_lfh_key_ = reader_.Get<uint32_t>(ntdll_ + layout_.lfh_key_rva);
    heap_key_ = reader_.Get<uint64_t>(ntdll_ + layout_.heap_globals_rva + layout_.globals_heap_key);
    lfh_key_ = reader_.Get<uint64_t>(ntdll_ + layout_.heap_globals_rva + layout_.globals_lfh_key);
    if (reader_.TakeFailure())
    {
        return false;
    }
    for (const auto& [address, segment] : addresses)
    {
        Heap heap;
        heap.record.address = address;
        heap.record.segment_heap = segment;
        if (segment)
        {
            DiscoverSegment(heap);
        }
        else
        {
            DiscoverNt(heap);
        }
        found_.push_back(std::move(heap));
        if (reader_.stopped())
        {
            return false;
        }
    }
    std::sort(copies_.begin(), copies_.end());
    for (auto& region : regions_.items)
    {
        if (!claims.count(region.record.allocation))
        {
            continue;
        }
        region.covered.resize(region.pages.size());
        region.reached.resize(region.pages.size());
        // Large blocks need no copy: their sizes were read above.
        if (std::binary_search(copies_.begin(), copies_.end(), region.record.allocation) && !reader_.Copy(region))
        {
            return false;
        }
    }
    return !reader_.stopped();
}

void wup::detail::HeapLedger::Cover(Heap& heap, uint64_t start, uint64_t end, uint32_t split)
{
    while (start < end)
    {
        const auto region = regions_.Find(start);
        if (!region || region->covered.empty())
        {
            // Uncommitted space inside a range has no owner and no bytes.
            const auto next = std::upper_bound(regions_.items.begin(), regions_.items.end(), start,
                [](uint64_t value, const LedgerRegion& item) { return value < item.record.address; });
            if (next == regions_.items.end() || next->record.allocation != allocation_)
            {
                return;
            }
            start = next->record.address;
            continue;
        }
        if (region->record.allocation != allocation_)
        {
            // The last half entry of an NT segment lies just past its end.
            return;
        }
        // Ranges come in ascending order, so anything below the end of the last one already has an owner.
        const auto stop = (std::min)(end, PageOf(start) + LedgerPage);
        const auto page = static_cast<size_t>((start - region->record.address) / LedgerPage);
        const auto owned = PageOf(start) + region->reached[page];
        if (start < owned)
        {
            Error(heap, L"Overlapping heap ranges", start);
            start = (std::min)(owned, stop);
        }
        const auto bytes = stop - start;
        if (bytes)
        {
            region->reached[page] = static_cast<uint16_t>(stop - PageOf(start));
        }
        region->covered[page] = static_cast<uint16_t>(region->covered[page] + bytes);
        auto& total = region->pages[page] & PrivatePage ? heap.record.resident_bytes : heap.record.non_resident_bytes;
        total[split] += bytes;
        start = stop;
    }
}

void wup::detail::HeapLedger::Block(
    Heap& heap, uint64_t start, uint64_t header, uint64_t requested, uint64_t end, uint32_t backend,
    bool sizeUnknown)
{
    // A freed VS block smaller than a page can wait in a list while still marked in use; larger ones cannot.
    const uint32_t split = backend != WupLedgerVs             ? WupLedgerLive :
        end - start - layout_.chunk_header_bytes < LedgerPage ? WupLedgerLiveVsSmall :
                                                                WupLedgerLiveVs;
    ++heap.record.blocks;
    heap.record.requested_bytes += requested;
    const auto before = heap.record.resident_bytes[split];
    Cover(heap, start, start + header, WupLedgerOverhead);
    Cover(heap, start + header, start + header + requested, split);
    ++block_count;
    if (blocks.size() < MaximumBlocks)
    {
        blocks.push_back({start + header, requested, heap.record.resident_bytes[split] - before,
            static_cast<uint32_t>(heaps.size()), static_cast<uint16_t>(backend), static_cast<uint16_t>(sizeUnknown)});
    }
    Cover(heap, start + header + requested, end, WupLedgerOverhead);
}

bool wup::detail::HeapLedger::ParseNtLfh(Heap& heap, uint64_t entry, uint64_t bytes)
{
    const uint64_t header = layout_.entry_bytes;
    const auto half = header / 2; // the first half of an entry belongs to the block before it
    const auto user = entry + header;
    const auto subsegment = reader_.Get<uint64_t>(user + layout_.user_subsegment);
    const auto offsets = reader_.Get<uint32_t>(user + layout_.user_offsets) ^ static_cast<uint32_t>(user) ^
        static_cast<uint32_t>(heap.record.address) ^ nt_lfh_key_;
    const uint64_t first = offsets & 0xffff;
    const uint64_t count = reader_.Get<uint16_t>(subsegment + layout_.subsegment_block_count);
    const uint64_t stride = reader_.Get<uint16_t>(subsegment + layout_.subsegment_block_size) * header;
    const auto owner = reader_.Get<uint64_t>(subsegment + layout_.subsegment_user);
    const auto bitmap = reader_.Get<uint64_t>(user + layout_.user_bitmap + 8);
    if (reader_.TakeFailure() || owner != user || !stride || !count || first < layout_.user_header_bytes ||
        header + first + count * stride > bytes || bitmap < user || bitmap + (count + 7) / 8 > user + first + half)
    {
        return false;
    }
    Cover(heap, entry + half, user + first + half, WupLedgerOverhead);
    for (uint64_t i = 0; i < count; ++i)
    {
        const auto block = user + first + i * stride;
        const auto busy = reader_.Get<uint8_t>(bitmap + i / 8) >> (i & 7);
        if (reader_.TakeFailure())
        {
            Error(heap, L"Unreadable block bitmap", block);
            continue;
        }
        if (!(busy & 1))
        {
            Cover(heap, block + half, block + stride + half, WupLedgerFree);
            continue;
        }
        // A block whose own size is not resident counts as completely used.
        bool unknown = !reader_.Allowed(block + layout_.entry_unused, 1);
        uint64_t unused = unknown ? half : reader_.Get<uint8_t>(block + layout_.entry_unused) & 0x3f;
        if (unused == 0x3f)
        {
            unknown = !reader_.Allowed(block + stride, 4);
            unused = unknown ? half : reader_.Get<uint32_t>(block + stride);
        }
        if (reader_.TakeFailure() || unused < half || unused > stride)
        {
            Error(heap, L"Invalid block size", block);
            continue;
        }
        Block(heap, block + half, half, stride - unused, block + stride + half, WupLedgerNtLfh, unknown);
    }
    Cover(heap, user + first + count * stride + half, entry + bytes + half, WupLedgerOverhead);
    return true;
}

void wup::detail::HeapLedger::ParseNt(Heap& heap)
{
    const uint64_t header = layout_.entry_bytes;
    const auto half = header / 2;
    for (const auto& segment : heap.nt)
    {
        Confine(segment.base);
        Cover(heap, segment.base, segment.first + half, WupLedgerOverhead);
        for (auto entry = segment.first; entry < segment.last;)
        {
            if (const auto gap = segment.uncommitted.find(entry); gap != segment.uncommitted.end() && gap->second)
            {
                entry += gap->second;
                Cover(heap, entry, entry + half, WupLedgerOverhead);
                continue;
            }
            const auto item = Decode(heap, entry);
            if (!item.valid || !item.bytes || item.bytes > segment.last - entry + header)
            {
                Error(heap, L"Invalid heap entry", entry);
                break;
            }
            const auto user = entry + header;
            const auto end = entry + item.bytes;
            if (!(item.flags & EntryBusy))
            {
                Cover(heap, entry + half, user, WupLedgerOverhead);
                Cover(heap, user, end + half, WupLedgerFree);
            }
            else if (item.flags & EntryInternal)
            {
                const bool lfh = item.bytes > header + layout_.user_header_bytes &&
                    reader_.Get<uint32_t>(user + layout_.user_signature) == NtLfhSignature;
                if (reader_.TakeFailure() || (lfh && !ParseNtLfh(heap, entry, item.bytes)))
                {
                    Error(heap, L"Invalid low-fragmentation blocks", user);
                }
                else if (!lfh)
                {
                    Cover(heap, entry + half, end + half, WupLedgerOverhead);
                }
            }
            else if (std::find(heap.internal.begin(), heap.internal.end(), user) != heap.internal.end() ||
                (item.bytes == 4 * header && segment.uncommitted.count(end)))
            {
                // The heap's own arrays, and the descriptor in front of an uncommitted range.
                Cover(heap, entry + half, end + half, WupLedgerOverhead);
            }
            else if (item.unused < half || item.unused > item.bytes)
            {
                Error(heap, L"Invalid block size", entry);
            }
            else
            {
                Block(heap, entry + half, half, item.bytes - item.unused, end + half, WupLedgerNt);
            }
            entry = end;
        }
    }
}

// The last two bytes of a block with unused space: one unused byte, or a 14-bit count. A block whose last page is not resident
// counts as completely used.
uint64_t wup::detail::HeapLedger::Unused(uint64_t end, bool& unknown)
{
    unknown = !reader_.Allowed(end - 2, 2);
    if (unknown)
    {
        return 0;
    }
    const auto tail = reader_.Get<uint16_t>(end - 2);
    return tail & 0x8000 ? 1 : tail & 0x3fff;
}

void wup::detail::HeapLedger::ParseLfh(Heap& heap, uint64_t start, uint64_t end)
{
    const auto encoded = reader_.Get<uint32_t>(start + layout_.lfh_offsets) ^ static_cast<uint32_t>(lfh_key_) ^
        static_cast<uint32_t>(start >> 12);
    const uint64_t size = (encoded >> (layout_.lfh_encoded_size * 8)) & 0xffff;
    const uint64_t first = (encoded >> (layout_.lfh_encoded_first * 8)) & 0xffff;
    const uint64_t count = reader_.Get<uint16_t>(start + layout_.lfh_count);
    // Freed blocks can wait in a list while the bitmap still shows them in use: next index + 1, then the length.
    const auto state = reader_.Get<uint32_t>(start + layout_.lfh_state);
    if (reader_.TakeFailure() || !size || !count || first < layout_.lfh_bitmap + (count + 31) / 32 * 8 ||
        first + count * size > end - start)
    {
        Error(heap, L"Invalid low-fragmentation blocks", start);
        return;
    }
    std::vector<bool> freed(static_cast<size_t>(count));
    auto next = state & 0xffff;
    for (auto left = state >> 16; left; --left)
    {
        if (!next || next > count || freed[next - 1])
        {
            Error(heap, L"Invalid delayed-free list", start);
            return;
        }
        freed[next - 1] = true;
        next = reader_.Get<uint16_t>(start + first + (next - 1) * size);
        if (reader_.TakeFailure())
        {
            Error(heap, L"Unreadable delayed-free list", start);
            return;
        }
    }
    Cover(heap, start, start + first, WupLedgerOverhead);
    for (uint64_t i = 0; i < count; ++i)
    {
        const auto block = start + first + i * size;
        const auto word = reader_.Get<uint64_t>(start + layout_.lfh_bitmap + i / 32 * 8) >> (i & 31);
        if (reader_.TakeFailure())
        {
            Error(heap, L"Unreadable block bitmap", block);
            continue;
        }
        if (!(word & 1) || freed[static_cast<size_t>(i)])
        {
            Cover(heap, block, block + size, WupLedgerFree);
            continue;
        }
        bool unknown = false;
        const auto unused = (word >> 32) & 1 ? Unused(block + size, unknown) : 0;
        if (reader_.TakeFailure() || unused > size)
        {
            Error(heap, L"Invalid block size", block);
            continue;
        }
        Block(heap, block, 0, size - unused, block + size, WupLedgerLfh, unknown);
    }
    Cover(heap, start + first + count * size, end, WupLedgerOverhead);
}

void wup::detail::HeapLedger::ParseVs(Heap& heap, uint64_t start, uint64_t end)
{
    const uint64_t header = layout_.chunk_header_bytes;
    auto chunk = start + ((layout_.vs_header_bytes + header - 1) & ~(header - 1));
    const auto limit = (std::min)(end, chunk + reader_.Get<uint16_t>(start + layout_.vs_size) * header);
    if (reader_.TakeFailure() || limit <= chunk)
    {
        Error(heap, L"Invalid variable-size blocks", start);
        return;
    }
    Cover(heap, start, chunk, WupLedgerOverhead);
    while (chunk < limit)
    {
        const auto sizes = reader_.Get<uint64_t>(chunk + layout_.chunk_sizes) ^ chunk ^ heap_key_;
        const auto field = [&](const BitField& bits)
        { return (sizes >> (bits.offset * 8 + bits.bit)) & Mask(bits.width); };
        const auto size = field(layout_.chunk_size) * header;
        if (reader_.TakeFailure() || size < header || size > limit - chunk)
        {
            Error(heap, L"Invalid variable-size block", chunk);
            return;
        }
        const auto next = chunk + size;
        if (!field(layout_.chunk_allocated))
        {
            Cover(heap, chunk, chunk + header, WupLedgerOverhead);
            Cover(heap, chunk + header, next, WupLedgerFree);
        }
        else if (!Bits(chunk, layout_.chunk_skip)) // skipped blocks belong to the allocator and stay unknown
        {
            bool unknown = false;
            const auto unused = Bits(chunk, layout_.chunk_unused) ? Unused(next, unknown) : 0;
            if (reader_.TakeFailure() || unused > size - header)
            {
                Error(heap, L"Invalid block size", chunk);
            }
            else
            {
                Block(heap, chunk, header, size - header - unused, next, WupLedgerVs, unknown);
            }
        }
        chunk = next;
    }
    Cover(heap, limit, end, WupLedgerOverhead);
}

void wup::detail::HeapLedger::ParseSegment(Heap& heap)
{
    if (heap.metadata_end)
    {
        const auto end = (std::max)(heap.metadata_end, heap.record.address + layout_.sh_bytes);
        Confine(heap.record.address);
        Cover(heap, PageOf(heap.record.address), end, WupLedgerOverhead);
    }
    for (const auto& context : heap.contexts)
    {
        for (const auto segment : context.segments)
        {
            Confine(segment);
            Cover(heap, segment, segment + (static_cast<uint64_t>(context.first) << context.shift), WupLedgerOverhead);
            for (auto i = context.first; i < layout_.range_count;)
            {
                const auto descriptor =
                    segment + layout_.page_segment_descriptors + static_cast<uint64_t>(i) * layout_.range_bytes;
                const auto flags = reader_.Get<uint8_t>(descriptor + layout_.range_flags);
                const uint32_t units = reader_.Get<uint8_t>(descriptor + layout_.range_units);
                const uint64_t unused = reader_.Get<uint32_t>(descriptor + layout_.range_unused);
                if (reader_.TakeFailure() || !units || units > layout_.range_count - i)
                {
                    Error(heap, L"Invalid page range", descriptor);
                    break;
                }
                const auto start = segment + (static_cast<uint64_t>(i) << context.shift);
                const auto end = start + (static_cast<uint64_t>(units) << context.shift);
                switch (flags)
                {
                case RangeFree:
                    Cover(heap, start, end, WupLedgerFree);
                    break;
                case RangeBlock:
                    if (unused > end - start)
                    {
                        Error(heap, L"Invalid block size", descriptor);
                    }
                    else
                    {
                        Block(heap, start, 0, end - start - unused, end, WupLedgerPageRange);
                    }
                    break;
                case RangeInternal:
                    Cover(heap, start, end, WupLedgerOverhead);
                    break;
                case RangeLfh:
                    ParseLfh(heap, start, end);
                    break;
                case RangeVs:
                    ParseVs(heap, start, end);
                    break;
                default:
                    Error(heap, L"Unsupported page range", descriptor);
                    break;
                }
                i += units;
            }
        }
    }
}

void wup::detail::HeapLedger::Parse()
{
    reader_.TakeFailure();
    for (auto& heap : found_)
    {
        if (heap.record.segment_heap)
        {
            ParseSegment(heap);
        }
        else
        {
            ParseNt(heap);
        }
        for (const auto& large : heap.large)
        {
            Confine(large.start);
            Block(heap, large.start, large.header, large.requested, large.end, large.backend);
        }
        heaps.push_back(heap.record);
    }
}
