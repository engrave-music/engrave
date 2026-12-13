// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Private Win64 ABI used by the memory and allocation probes.
namespace win32_probe {
using BOOL = int;
using DWORD = unsigned long;
using HANDLE = void *;
using ULONG_PTR = __UINTPTR_TYPE__;
using SIZE_T = __SIZE_TYPE__;
struct HINSTANCE__;
using HMODULE = HINSTANCE__ *;

static_assert(sizeof(BOOL) == 4 && sizeof(DWORD) == 4 && sizeof(wchar_t) == 2);
static_assert(sizeof(HANDLE) == 8 && sizeof(ULONG_PTR) == 8 && sizeof(SIZE_T) == 8);

struct PROCESS_MEMORY_COUNTERS {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
};

static_assert(sizeof(PROCESS_MEMORY_COUNTERS) == 72 && alignof(PROCESS_MEMORY_COUNTERS) == 8);
static_assert(__builtin_offsetof(PROCESS_MEMORY_COUNTERS, PeakWorkingSetSize) == 8);

extern "C" {
__declspec(dllimport) HANDLE __stdcall GetCurrentProcess();
__declspec(dllimport) BOOL __stdcall K32GetProcessMemoryInfo(HANDLE, PROCESS_MEMORY_COUNTERS *, DWORD);
__declspec(dllimport) HMODULE __stdcall GetModuleHandleW(const wchar_t *);
__declspec(dllimport) BOOL __stdcall VirtualProtect(void *, SIZE_T, DWORD, DWORD *);
}

inline SIZE_T peak_working_set_bytes() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0;
    return counters.PeakWorkingSetSize;
}

// PE32+ views omit fields that the allocation probes never inspect.
#pragma pack(push, 2)

struct IMAGE_DOS_HEADER {
    unsigned short unused[30];
    long e_lfanew;
};

#pragma pack(pop)
static_assert(sizeof(IMAGE_DOS_HEADER) == 64 && alignof(IMAGE_DOS_HEADER) == 2);
static_assert(__builtin_offsetof(IMAGE_DOS_HEADER, e_lfanew) == 60);

struct IMAGE_DATA_DIRECTORY {
    DWORD VirtualAddress;
    DWORD Size;
};

static_assert(sizeof(IMAGE_DATA_DIRECTORY) == 8 && alignof(IMAGE_DATA_DIRECTORY) == 4);
static_assert(__builtin_offsetof(IMAGE_DATA_DIRECTORY, VirtualAddress) == 0);

constexpr unsigned IMAGE_DIRECTORY_ENTRY_IMPORT = 1;

struct IMAGE_NT_HEADERS {
    unsigned char unused[136];
    IMAGE_DATA_DIRECTORY DataDirectory[16];
};

static_assert(sizeof(IMAGE_NT_HEADERS) == 264 && alignof(IMAGE_NT_HEADERS) == 4);
static_assert(__builtin_offsetof(IMAGE_NT_HEADERS, DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress) == 144);

struct IMAGE_IMPORT_DESCRIPTOR {
    DWORD OriginalFirstThunk;
    DWORD TimeDateStamp;
    DWORD ForwarderChain;
    DWORD Name;
    DWORD FirstThunk;
};

static_assert(sizeof(IMAGE_IMPORT_DESCRIPTOR) == 20 && alignof(IMAGE_IMPORT_DESCRIPTOR) == 4);
static_assert(__builtin_offsetof(IMAGE_IMPORT_DESCRIPTOR, OriginalFirstThunk) == 0);
static_assert(__builtin_offsetof(IMAGE_IMPORT_DESCRIPTOR, Name) == 12 && __builtin_offsetof(IMAGE_IMPORT_DESCRIPTOR, FirstThunk) == 16);

struct IMAGE_THUNK_DATA {
    union {
        ULONG_PTR Function;
        ULONG_PTR Ordinal;
        ULONG_PTR AddressOfData;
    } u1;
};

static_assert(sizeof(IMAGE_THUNK_DATA) == 8 && alignof(IMAGE_THUNK_DATA) == 8 && __builtin_offsetof(IMAGE_THUNK_DATA, u1) == 0);

struct IMAGE_IMPORT_BY_NAME {
    unsigned short Hint;
    char Name[1];
};

static_assert(sizeof(IMAGE_IMPORT_BY_NAME) == 4 && alignof(IMAGE_IMPORT_BY_NAME) == 2);
static_assert(__builtin_offsetof(IMAGE_IMPORT_BY_NAME, Name) == 2);

constexpr DWORD PAGE_READWRITE = 0x04;

constexpr bool IMAGE_SNAP_BY_ORDINAL(ULONG_PTR ordinal) { return (ordinal & (1ULL << 63)) != 0; }
} // namespace win32_probe
