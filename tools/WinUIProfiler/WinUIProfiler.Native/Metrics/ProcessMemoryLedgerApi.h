#pragma once
#include "HeapLayout.h"
#include "..\Exports.h"
#include <psapi.h>

namespace wup::detail
{
// Every call that can touch the target, so tests can replace Windows with a scripted process.
struct LedgerApi
{
    HANDLE (*open)(uint32_t pid);
    BOOL (*close)(HANDLE handle);
    LONG (*create_state)(HANDLE* state, HANDLE process);
    LONG (*suspend)(HANDLE state, HANDLE process);
    BOOL (*counter)(HANDLE process, const WupProcessIdentity* identity, uint64_t* bytes);
    SIZE_T (*query_region)(HANDLE process, uint64_t address, MEMORY_BASIC_INFORMATION* region);
    BOOL (*query_pages)(HANDLE process, PSAPI_WORKING_SET_EX_INFORMATION* pages, uint32_t bytes);
    BOOL (*read)(HANDLE process, uint64_t address, void* buffer, SIZE_T bytes, SIZE_T* read);
    uint32_t (*threads)(uint32_t pid, WupLedgerThread* threads, uint32_t capacity);
    uint64_t (*peb)(HANDLE process);
    BOOL (*same_machine)(HANDLE process);
    BOOL (*mapping)(HANDLE process, uint64_t address, wchar_t* path, uint32_t characters);
    BOOL (*layout)(const wchar_t* pdb, HeapLayout* layout, wchar_t* error, uint32_t characters);
    uint64_t ntdll;
    uint64_t maximum_address;
};
const LedgerApi& WindowsLedgerApi();
}