#include "HeapLayout.h"
#define _NO_CVCONST_H
#include <DbgHelp.h>
#include <cstring>
#include <cwchar>
#include <memory>
#include <mutex>
#include <vector>

namespace
{
using wup::detail::BitField;
std::mutex g_dbghelp; // DbgHelp is not thread safe.

template <typename T>
bool Resolve(HMODULE module, const char* name, T& function)
{
    const auto address = GetProcAddress(module, name);
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    return address != nullptr;
}

// Another process holds the same ntdll in memory, so our own copy identifies it even if the file changed on disk.
bool LoadedNtdll(GUID& guid, DWORD& age, DWORD& size)
{
    const auto base = reinterpret_cast<const BYTE*>(GetModuleHandleW(L"ntdll.dll"));
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    size = nt->OptionalHeader.SizeOfImage;
    const auto directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const auto entries = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base + directory.VirtualAddress);
    for (DWORD i = 0; i < directory.Size / sizeof(*entries); ++i)
    {
        const auto& entry = entries[i];
        if (entry.Type != IMAGE_DEBUG_TYPE_CODEVIEW || entry.SizeOfData < 24 || !entry.AddressOfRawData)
        {
            continue;
        }
        const auto data = base + entry.AddressOfRawData;
        if (std::memcmp(data, "RSDS", 4) == 0)
        {
            std::memcpy(&guid, data + 4, sizeof(guid));
            std::memcpy(&age, data + 20, sizeof(age));
            return true;
        }
    }
    return false;
}

class Symbols
{
public:
    ~Symbols()
    {
        if (initialized_)
        {
            cleanup_(Id());
        }
        if (module_)
        {
            FreeLibrary(module_);
        }
    }

    bool Open(const wchar_t* pdb, std::wstring& error)
    {
        module_ = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module_ || !Resolve(module_, "SymInitializeW", initialize_) || !Resolve(module_, "SymCleanup", cleanup_) ||
            !Resolve(module_, "SymSetOptions", options_) || !Resolve(module_, "SymLoadModuleExW", load_) ||
            !Resolve(module_, "SymGetModuleInfoW64", info_) || !Resolve(module_, "SymGetTypeFromNameW", type_) ||
            !Resolve(module_, "SymGetTypeInfo", query_) || !Resolve(module_, "SymFromNameW", name_))
        {
            error = L"Windows dbghelp.dll is not available.";
            return false;
        }
        GUID guid{};
        DWORD age = 0;
        DWORD size = 0;
        if (!LoadedNtdll(guid, age, size))
        {
            error = L"The loaded ntdll.dll has no symbol identity.";
            return false;
        }
        options_(SYMOPT_EXACT_SYMBOLS | SYMOPT_FAIL_CRITICAL_ERRORS);
        initialized_ = initialize_(Id(), L"", FALSE) != FALSE;
        if (!initialized_ || !load_(Id(), nullptr, pdb, nullptr, Base, size, nullptr, 0))
        {
            error = L"The ntdll symbol file could not be loaded (error " + std::to_wstring(GetLastError()) + L").";
            return false;
        }
        IMAGEHLP_MODULEW64 info{};
        info.SizeOfStruct = sizeof(info);
        if (!info_(Id(), Base, &info) || info.PdbSig70 != guid)
        {
            error = L"The ntdll symbol file does not match the loaded ntdll.dll.";
            return false;
        }
        return true;
    }

    bool Type(const wchar_t* name, ULONG& index, uint32_t& size)
    {
        Symbol symbol;
        ULONG64 length = 0;
        if (!type_(Id(), Base, name, symbol.get()) ||
            !query_(Id(), Base, symbol.get()->TypeIndex, TI_GET_LENGTH, &length) || length > UINT32_MAX)
        {
            return false;
        }
        index = symbol.get()->TypeIndex;
        size = static_cast<uint32_t>(length);
        return true;
    }

    bool Field(const wchar_t* type, const wchar_t* field, BitField& result, uint32_t* bytes = nullptr)
    {
        ULONG index = 0;
        uint32_t size = 0;
        DWORD count = 0;
        if (!Type(type, index, size) || !query_(Id(), Base, index, TI_GET_CHILDRENCOUNT, &count) || count > 4096)
        {
            return false;
        }
        std::vector<ULONG> storage((sizeof(TI_FINDCHILDREN_PARAMS) / sizeof(ULONG)) + count + 1);
        const auto children = reinterpret_cast<TI_FINDCHILDREN_PARAMS*>(storage.data());
        children->Count = count;
        if (!query_(Id(), Base, index, TI_FINDCHILDREN, children))
        {
            return false;
        }
        for (DWORD i = 0; i < count; ++i)
        {
            const auto child = children->ChildId[i];
            WCHAR* text = nullptr;
            if (!query_(Id(), Base, child, TI_GET_SYMNAME, &text) || !text)
            {
                continue;
            }
            const std::unique_ptr<WCHAR, decltype(&LocalFree)> owner(text, LocalFree);
            if (std::wcscmp(text, field) != 0)
            {
                continue;
            }
            DWORD offset = 0;
            DWORD childType = 0;
            ULONG64 length = 0;
            if (!query_(Id(), Base, child, TI_GET_OFFSET, &offset) || !query_(Id(), Base, child, TI_GET_TYPEID, &childType))
            {
                return false;
            }
            DWORD bit = 0;
            const bool isBit = query_(Id(), Base, child, TI_GET_BITPOSITION, &bit) != FALSE;
            // A bit field reports its width as the member length; other members take the length of their type.
            if (!query_(Id(), Base, isBit ? child : childType, TI_GET_LENGTH, &length) || length > UINT32_MAX)
            {
                return false;
            }
            result = {offset, isBit ? bit : 0, static_cast<uint32_t>(isBit ? length : length * 8)};
            if (bytes)
            {
                *bytes = static_cast<uint32_t>(length);
            }
            return offset < size;
        }
        return false;
    }

    bool Global(const wchar_t* name, uint32_t& rva)
    {
        Symbol symbol;
        if (!name_(Id(), name, symbol.get()) || symbol.get()->Address < Base || symbol.get()->Address - Base > UINT32_MAX)
        {
            return false;
        }
        rva = static_cast<uint32_t>(symbol.get()->Address - Base);
        return true;
    }

private:
    class Symbol
    {
    public:
        Symbol()
        {
            get()->SizeOfStruct = sizeof(SYMBOL_INFOW);
            get()->MaxNameLen = 255;
        }
        SYMBOL_INFOW* get() { return reinterpret_cast<SYMBOL_INFOW*>(bytes_); }

    private:
        alignas(SYMBOL_INFOW) BYTE bytes_[sizeof(SYMBOL_INFOW) + 256 * sizeof(wchar_t)]{};
    };

    static constexpr DWORD64 Base = 0x180000000;
    HANDLE Id() { return this; }
    HMODULE module_ = nullptr;
    bool initialized_ = false;
    decltype(&SymInitializeW) initialize_{};
    decltype(&SymCleanup) cleanup_{};
    decltype(&SymSetOptions) options_{};
    decltype(&SymLoadModuleExW) load_{};
    decltype(&SymGetModuleInfoW64) info_{};
    decltype(&SymGetTypeFromNameW) type_{};
    decltype(&SymGetTypeInfo) query_{};
    decltype(&SymFromNameW) name_{};
};
}

bool wup::detail::LoadHeapLayout(const wchar_t* pdb, HeapLayout& layout, std::wstring& error)
{
    const std::lock_guard lock(g_dbghelp);
    Symbols symbols;
    if (!symbols.Open(pdb, error))
    {
        return false;
    }
    HeapLayout result{};
    const auto missing = [&](const wchar_t* type, const wchar_t* field)
    {
        error = std::wstring(L"The ntdll symbols do not describe ") + type + L"." + field + L".";
        return false;
    };
    BitField found{};
#define X(name, type, field) \
    if (!symbols.Field(type, field, found) || found.bit) \
    { \
        return missing(type, field); \
    } \
    result.name = found.offset;
    WUP_HEAP_FIELDS(X)
#undef X
#define X(name, type, field) \
    if (!symbols.Field(type, field, result.name)) \
    { \
        return missing(type, field); \
    }
    WUP_HEAP_BITS(X)
#undef X
    ULONG index = 0;
#define X(name, type) \
    if (!symbols.Type(type, index, result.name) || !result.name) \
    { \
        return missing(type, L"size"); \
    }
    WUP_HEAP_SIZES(X)
#undef X
    uint32_t contexts = 0;
    uint32_t ranges = 0;
    if (!symbols.Field(L"_SEGMENT_HEAP", L"SegContexts", found, &contexts) ||
        !symbols.Field(L"_HEAP_PAGE_SEGMENT", L"DescArray", found, &ranges))
    {
        return missing(L"_SEGMENT_HEAP", L"SegContexts");
    }
    result.context_count = contexts / result.context_bytes;
    result.range_count = ranges / result.range_bytes;
    if (!symbols.Global(L"RtlpLFHKey", result.lfh_key_rva) ||
        !symbols.Global(L"RtlpHpHeapGlobals", result.heap_globals_rva))
    {
        error = L"The ntdll symbols have no heap encoding keys.";
        return false;
    }
    // The parser depends on these shapes. A different one means a heap format it does not know.
    if (result.entry_bytes != 16 || result.entry_size != 8 || result.entry_flags != 10 || result.entry_unused != 15 ||
        result.chunk_header_bytes != 16 || result.chunk_sizes != 0 || !result.context_count ||
        result.context_count > 8 || result.range_count != 256 || result.lfh_encoded_size + 2 > 4 ||
        result.lfh_encoded_first + 2 > 4)
    {
        error = L"The ntdll symbols describe a heap format that is not supported.";
        return false;
    }
    layout = result;
    return true;
}