#include "TagTables.h"
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <string>
#include <unordered_set>

namespace
{
using namespace wup::detail;
constexpr char ExportName[] = "AllocationTagTableV1";
constexpr uint64_t Magic = 0x3142415447415441; // "ATAGTAB1"
constexpr uint16_t Major = 1;
constexpr uint64_t AddressMask = ~0xfull;
constexpr uint64_t SiteIndexed = 1;
constexpr uint64_t SizeInMib = 2;
constexpr uint32_t KindInner = 3; // inside a block that another allocator already owns
constexpr uint32_t MaximumExports = 1'000'000;
constexpr uint32_t MaximumShards = 4096;
constexpr uint32_t MaximumStride = 4096;
constexpr uint64_t MaximumCopy = 256ull << 20; // of all tables together
constexpr size_t MaximumEntries = static_cast<size_t>(HeapLedger::MaximumBlocks);
constexpr uint32_t MaximumSites = 200'000;

struct Header
{
    uint64_t magic;
    uint16_t major;
    uint16_t minor;
    uint32_t header_size;
    uint32_t layer;
    uint32_t flags;
    uint32_t shard_count;
    uint32_t shard_stride;
    uint32_t entry_size;
    uint32_t site_size;
    uint64_t module_base;
    uint64_t heap_handle;
    uint64_t sites;
    uint32_t site_count;
    uint32_t site_capacity;
    uint32_t site_overflows;
    uint32_t stack_threshold;
    uint64_t site_index;
    uint64_t site_index_bytes;
    char label[32];
};
struct Shard
{
    uint32_t sequence;
    uint32_t active;
    struct
    {
        uint64_t entries;
        uint32_t capacity;
        uint32_t reserved;
    } buffers[2];
    uint64_t lock;
    uint32_t live;
    uint32_t dropped;
    uint32_t replaced;
    uint32_t untracked_frees;
};
struct Entry
{
    uint64_t address;
    uint32_t size;
    uint32_t site;
};
struct Site
{
    uint64_t name;
    uint32_t pool_tag;
    uint16_t frame_count;
    uint16_t reserved;
    uint64_t frames[WUP_LEDGER_FRAMES];
};
static_assert(sizeof(Header) == 128 && sizeof(Shard) == 64 && sizeof(Entry) == 16 && sizeof(Site) == 128);
}

wup::detail::TagTables::TagTables(LedgerRegions& regions, LedgerReader& reader) : regions_(regions), reader_(reader)
{
}

bool wup::detail::TagTables::Copy()
{
    uint64_t last = 0;
    for (size_t i = 0; i < regions_.items.size(); ++i)
    {
        const auto module = regions_.items[i].record.allocation;
        if (regions_.items[i].record.type != MEM_IMAGE || module == last)
        {
            continue;
        }
        last = module;
        uint64_t end = module;
        for (size_t next = i; next < regions_.items.size() && regions_.items[next].record.allocation == module; ++next)
        {
            end = regions_.items[next].record.address + regions_.items[next].record.bytes;
        }
        const auto absent = reader_.absent();
        auto table = FindExport(module, end - module);
        if (!table && reader_.absent() != absent)
        {
            table = FindHeader(module, i);
        }
        if (table)
        {
            CopyTable(module, table, end);
        }
        if (reader_.stopped())
        {
            return false;
        }
    }
    return true;
}

uint64_t wup::detail::TagTables::FindExport(uint64_t module, uint64_t mapped)
{
    reader_.TakeFailure();
    const auto dos = reader_.Get<IMAGE_DOS_HEADER>(module);
    // A damaged header can point outside the module, where a read could succeed in unrelated memory.
    uint64_t size = mapped;
    const auto inside = [&size](uint64_t rva, uint64_t bytes) { return rva && rva <= size && bytes <= size - rva; };
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 || !inside(dos.e_lfanew, sizeof(IMAGE_NT_HEADERS64)))
    {
        return 0;
    }
    const auto nt = reader_.Get<IMAGE_NT_HEADERS64>(module + dos.e_lfanew);
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    {
        return 0;
    }
    const auto directory = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    size = (std::min)(mapped, static_cast<uint64_t>(nt.OptionalHeader.SizeOfImage));
    if (!inside(directory.VirtualAddress, sizeof(IMAGE_EXPORT_DIRECTORY)))
    {
        return 0;
    }
    const auto exports = reader_.Get<IMAGE_EXPORT_DIRECTORY>(module + directory.VirtualAddress);
    if (reader_.TakeFailure() || exports.NumberOfNames > MaximumExports ||
        !inside(exports.AddressOfNames, 4ull * exports.NumberOfNames) ||
        !inside(exports.AddressOfNameOrdinals, 2ull * exports.NumberOfNames) ||
        !inside(exports.AddressOfFunctions, 4ull * exports.NumberOfFunctions))
    {
        return 0;
    }
    // The linker sorts export names.
    for (uint32_t low = 0, high = exports.NumberOfNames; low < high;)
    {
        const auto middle = low + (high - low) / 2;
        const auto nameRva = reader_.Get<uint32_t>(module + exports.AddressOfNames + 4ull * middle);
        if (!inside(nameRva, sizeof(ExportName)))
        {
            return 0;
        }
        int order = 0;
        for (size_t i = 0; i < sizeof(ExportName) && !order; ++i)
        {
            const auto letter = reader_.Get<uint8_t>(module + nameRva + i);
            order = static_cast<int>(static_cast<uint8_t>(ExportName[i])) - letter;
        }
        if (reader_.TakeFailure())
        {
            return 0;
        }
        if (!order)
        {
            const auto ordinal = reader_.Get<uint16_t>(module + exports.AddressOfNameOrdinals + 2ull * middle);
            const auto rva = ordinal < exports.NumberOfFunctions
                ? reader_.Get<uint32_t>(module + exports.AddressOfFunctions + 4ull * ordinal) : 0;
            // An address inside the export directory is the text of a forwarder.
            const bool forwarder = rva >= directory.VirtualAddress && rva - directory.VirtualAddress < directory.Size;
            return reader_.TakeFailure() || forwarder || !inside(rva, sizeof(Header)) ? 0 : module + rva;
        }
        order < 0 ? high = middle : low = middle + 1;
    }
    return 0;
}

// For a module whose export data is not resident. A table in use has been written, so its header is on a private page of the module.
uint64_t wup::detail::TagTables::FindHeader(uint64_t module, size_t firstRegion)
{
    reader_.TakeFailure();
    bool absent = false;
    for (auto i = firstRegion; i < regions_.items.size() && regions_.items[i].record.allocation == module; ++i)
    {
        const auto& region = regions_.items[i];
        for (size_t page = 0; page < region.pages.size(); ++page)
        {
            // Windows changes an image page from PAGE_WRITECOPY to PAGE_READWRITE when it is first written.
            absent |= !(region.pages[page] & ResidentPage) && (region.record.protection & PAGE_READWRITE);
            if (!(region.pages[page] & PrivatePage) || !(region.record.protection & (PAGE_READWRITE | PAGE_WRITECOPY)))
            {
                continue;
            }
            const auto start = region.record.address + page * LedgerPage;
            std::array<uint64_t, LedgerPage / sizeof(uint64_t)> data;
            if (!reader_.Read(start, data.data(), sizeof(data)))
            {
                continue;
            }
            for (size_t at = 0; at < data.size(); ++at)
            {
                const auto address = start + at * sizeof(uint64_t);
                if (data[at] == Magic && reader_.Get<uint64_t>(address + offsetof(Header, module_base)) == module &&
                    !reader_.TakeFailure())
                {
                    return address;
                }
            }
        }
    }
    reader_.TakeFailure();
    unsearched_ |= absent;
    return 0;
}

bool wup::detail::TagTables::CopyArray(
    uint64_t address, uint64_t bytes, std::vector<uint8_t>& output, uint64_t& absent)
{
    output.clear();
    absent = 0;
    const auto region = regions_.Find(address);
    if (!region || bytes > region->record.address + region->record.bytes - address)
    {
        return false;
    }
    const auto total = bytes + (region->slots.empty() ? LedgerReader::ResidentBytes(*region) : 0);
    if (total > MaximumCopy - copied_)
    {
        return false;
    }
    copied_ += total;
    output.resize(static_cast<size_t>(bytes));
    return bytes == 0 || (reader_.Copy(*region) && reader_.ReadResident(address, output.data(), output.size(), absent));
}

void wup::detail::TagTables::CopyTable(uint64_t module, uint64_t address, uint64_t moduleEnd)
{
    const auto index = static_cast<uint32_t>(tables.size());
    auto& table = tables.emplace_back();
    table.module = module;
    table.address = address;
    const auto problem = [&](const wchar_t* text)
    {
        if (!table.problem[0])
        {
            wcsncpy_s(table.problem, text, _TRUNCATE);
        }
    };
    Header header{};
    if (!reader_.Read(address, &header, sizeof(header)))
    {
        return problem(L"The table header could not be read.");
    }
    if (header.magic != Magic || header.major != Major || header.header_size < sizeof(Header) ||
        header.header_size > LedgerPage || header.shard_stride < sizeof(Shard) || header.shard_stride > MaximumStride ||
        header.shard_count > MaximumShards || header.entry_size < sizeof(Entry) || header.entry_size > MaximumStride ||
        header.site_size < sizeof(Site) || header.site_size > MaximumStride ||
        header.header_size + static_cast<uint64_t>(header.shard_count) * header.shard_stride > moduleEnd - address)
    {
        return problem(L"The table has an unknown format.");
    }
    table.layer = header.layer;
    table.flags = header.flags;
    table.site_overflows = header.site_overflows;
    table.stack_threshold = header.stack_threshold;
    for (size_t i = 0; i + 1 < std::size(table.label) && header.label[i]; ++i)
    {
        const auto letter = header.label[i];
        table.label[i] = letter >= ' ' && letter <= '~' ? letter : '?';
    }

    const auto addMemory = [&](uint64_t base, uint64_t bytes)
    {
        if (base && bytes)
        {
            memory.push_back({base, bytes, index, 0});
        }
    };
    std::vector<uint8_t> bytes;
    uint64_t absent = 0;
    const auto firstSite = static_cast<uint32_t>(sites.size());
    uint32_t siteCount = 0;
    if (header.sites && header.site_capacity)
    {
        addMemory(header.sites, static_cast<uint64_t>(header.site_capacity) * header.site_size);
        const auto count = (std::min)(header.site_count, header.site_capacity);
        if (count > MaximumSites - (std::min)(sites.size(), static_cast<size_t>(MaximumSites)))
        {
            problem(L"The process has too many call site records.");
        }
        else if (CopyArray(header.sites, static_cast<uint64_t>(count) * header.site_size, bytes, absent))
        {
            // Every record up to the count was written, so a page that is not resident has lost some.
            if (absent)
            {
                problem(L"Part of the table is outside the working set.");
            }
            siteCount = count;
            sites.reserve(sites.size() + count);
        }
        else
        {
            problem(L"The call site records could not be read.");
        }
    }
    addMemory(header.site_index, header.site_index_bytes);
    std::unordered_map<uint64_t, std::string> names;
    for (uint32_t i = 0; i < siteCount && reader_.Continue(); ++i)
    {
        Site source;
        std::memcpy(&source, bytes.data() + static_cast<size_t>(i) * header.site_size, sizeof(source));
        auto& site = sites.emplace_back();
        site.table = index;
        site.pool_tag = source.pool_tag;
        site.frame_count = (std::min)(static_cast<uint32_t>(source.frame_count), WUP_LEDGER_FRAMES);
        std::copy_n(source.frames, site.frame_count, site.frames);
        if (source.name)
        {
            const auto [name, added] = names.try_emplace(source.name);
            for (uint64_t at = 0; added && at + 1 < std::size(site.name); ++at)
            {
                char letter = 0;
                if (!reader_.Read(source.name + at, &letter, 1) || !letter)
                {
                    break;
                }
                name->second += letter >= ' ' && letter <= '~' ? letter : '?';
            }
            std::copy_n(name->second.data(), name->second.size(), site.name);
        }
    }

    // Entries refer to call sites by position, so all of them must be there.
    for (uint32_t i = 0; i < header.shard_count && reader_.Continue(); ++i)
    {
        Shard shard{};
        if (!reader_.Read(address + header.header_size + static_cast<uint64_t>(i) * header.shard_stride, &shard, sizeof(shard)))
        {
            problem(L"Part of the table could not be read.");
            break;
        }
        table.dropped += shard.dropped;
        table.replaced += shard.replaced;
        table.untracked_frees += shard.untracked_frees;
        table.busy_shards += (shard.sequence & 1) != 0;
        for (const auto& buffer : shard.buffers)
        {
            addMemory(buffer.entries, static_cast<uint64_t>(buffer.capacity) * header.entry_size);
        }
        if (shard.active > 1)
        {
            problem(L"The table has an unknown format.");
            continue;
        }
        const auto& active = shard.buffers[shard.active];
        if (!active.entries || !active.capacity)
        {
            continue;
        }
        if (!CopyArray(active.entries, static_cast<uint64_t>(active.capacity) * header.entry_size, bytes, absent))
        {
            problem(L"Part of the table could not be read.");
            continue;
        }
        // An address can appear twice when the process stopped while the table moved an entry.
        std::unordered_set<uint64_t> seen;
        seen.reserve((std::min)({static_cast<size_t>(shard.live), bytes.size() / header.entry_size, MaximumEntries}));
        size_t count = 0;
        for (size_t at = 0; at < bytes.size(); at += header.entry_size)
        {
            if (++count % 4096 == 0 && !reader_.Continue())
            {
                break;
            }
            Entry source;
            std::memcpy(&source, bytes.data() + at, sizeof(source));
            const auto block = source.address & AddressMask;
            if (!block)
            {
                continue;
            }
            if (entries.size() == MaximumEntries || seen.size() == MaximumEntries)
            {
                problem(L"The process has too many tagged allocations.");
                break;
            }
            if (!seen.insert(block).second)
            {
                ++table.repeated;
                continue;
            }
            const auto kind = static_cast<uint32_t>(source.address >> 2) & 3;
            if (kind == KindInner)
            {
                ++table.inner;
                continue;
            }
            ++table.entries;
            const bool mib = (source.address & SizeInMib) != 0;
            WupLedgerTagEntry entry{};
            entry.address = block;
            entry.bytes = mib ? static_cast<uint64_t>(source.size) << 20 : source.size;
            entry.kind = kind;
            entry.size_in_mib = mib;
            entry.table = index;
            entry.site = WUP_LEDGER_NO_SITE;
            if (source.address & SiteIndexed)
            {
                if (source.site < siteCount)
                {
                    entry.site = firstSite + source.site;
                }
            }
            else if (source.site && header.module_base)
            {
                entry.caller = header.module_base + source.site;
            }
            entries.push_back(entry);
        }
        // Most pages that are not resident were never used and have no entries.
        if (absent && seen.size() < shard.live)
        {
            problem(L"Part of the table is outside the working set.");
        }
    }
    if (reader_.stopped())
    {
        problem(L"The time or size limit was reached while reading the table.");
    }
}