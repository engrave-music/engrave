// SPDX-License-Identifier: GPL-3.0-only
// Windows counting probe only: patch the executable's UCRT import slots. Static
// engine and codec objects are covered; allocations internal to external DLLs
// (cairo, system libraries, CRT internals) are outside this accounting boundary.

#include <new> // std::align_val_t / std::nothrow_t in the global operator new overloads
#include <stdlib.h>

#include <malloc.h>

#include "win32_probe.h"

import loia;
import engrave.audio;

using Metrics = engrave::base::audio::test::AllocationMetrics;

namespace {
auto original_malloc = &::malloc;
auto original_realloc = &::realloc;
auto original_free = &::free;
auto original_calloc = &::calloc;

void *count_malloc(loia::usize n) {
    Metrics::count(Metrics::OP_MALLOC);
    return original_malloc(n);
}

void *count_realloc(void *p, loia::usize n) {
    Metrics::count(Metrics::OP_REALLOC);
    return original_realloc(p, n);
}

void count_free(void *p) {
    if (p) Metrics::count(Metrics::OP_FREE);
    original_free(p);
}

void *count_calloc(loia::usize n, loia::usize s) {
    Metrics::count(Metrics::OP_CALLOC);
    return original_calloc(n, s);
}
} // namespace

void install_allocation_hooks() {
    using namespace win32_probe;
    auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
    auto *dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
    auto *nt = reinterpret_cast<IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    auto *desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + nt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    unsigned installed = 0;
    for (; desc->Name; ++desc) {
        if (!desc->OriginalFirstThunk) continue;
        auto *names = reinterpret_cast<IMAGE_THUNK_DATA *>(base + desc->OriginalFirstThunk);
        auto *slots = reinterpret_cast<IMAGE_THUNK_DATA *>(base + desc->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto *entry = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData);
            const loia::StrView name(entry->Name);
            ULONG_PTR replacement = 0;
            if (name == "malloc") {
                original_malloc = reinterpret_cast<decltype(original_malloc)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_malloc);
                installed |= 1;
            }
            if (name == "realloc") {
                original_realloc = reinterpret_cast<decltype(original_realloc)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_realloc);
                installed |= 2;
            }
            if (name == "free") {
                original_free = reinterpret_cast<decltype(original_free)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_free);
                installed |= 4;
            }
            if (name == "calloc") {
                original_calloc = reinterpret_cast<decltype(original_calloc)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_calloc);
            }
            if (!replacement) continue;
            DWORD previous = 0, ignored = 0;
            if (!VirtualProtect(&slots->u1.Function, sizeof(ULONG_PTR), PAGE_READWRITE, &previous))
                loia::panic("IAT VirtualProtect failed");
            slots->u1.Function = replacement;
            if (!VirtualProtect(&slots->u1.Function, sizeof(ULONG_PTR), previous, &ignored)) loia::panic("IAT protection restore failed");
        }
    }
    if (installed != 7) loia::panic("malloc/realloc/free imports not all hooked");
    Metrics::enabled = true;
    auto *p = count_malloc(16);
    if (!p) loia::oom_abort();
    auto *q = count_realloc(p, 32);
    if (!q) {
        count_free(p);
        loia::oom_abort();
    }
    count_free(q);
    // Keep the allocation pair observable in optimized builds so the CRT calls reach the counters.
    void *(*volatile allocate)(loia::usize) = &::operator new;
    void (*volatile deallocate)(void *) noexcept = &::operator delete;
    auto *object = allocate(16);
    deallocate(object);
    Metrics::enabled = false;
    if (Metrics::counts[0][Metrics::OP_NEW] != 1 || Metrics::counts[0][Metrics::OP_DELETE] != 1 ||
        Metrics::counts[0][Metrics::OP_MALLOC] < 2 || Metrics::counts[0][Metrics::OP_REALLOC] != 1 ||
        Metrics::counts[0][Metrics::OP_FREE] < 2)
        loia::panic("allocation hook self-check failed");
    for (auto &phase : Metrics::counts)
        for (auto &count : phase) count = 0;
}

void *operator new(loia::usize n) {
    Metrics::count(Metrics::OP_NEW);
    if (auto *p = ::malloc(n ? n : 1)) return p;
    loia::oom_abort();
}

void *operator new[](loia::usize n) { return ::operator new(n); }

void operator delete(void *p) noexcept {
    if (p) Metrics::count(Metrics::OP_DELETE);
    ::free(p);
}

void operator delete[](void *p) noexcept { ::operator delete(p); }

void operator delete(void *p, loia::usize) noexcept { ::operator delete(p); }

void operator delete[](void *p, loia::usize) noexcept { ::operator delete(p); }

void *operator new(loia::usize n, std::align_val_t a) {
    Metrics::count(Metrics::OP_NEW);
    Metrics::count(Metrics::OP_ALIGNED_NEW);
    if (auto *p = _aligned_malloc(n ? n : 1, static_cast<loia::usize>(a))) return p;
    loia::oom_abort();
}

void *operator new[](loia::usize n, std::align_val_t a) { return ::operator new(n, a); }

void operator delete(void *p, std::align_val_t) noexcept {
    if (p) Metrics::count(Metrics::OP_DELETE);
    _aligned_free(p);
}

void operator delete[](void *p, std::align_val_t a) noexcept { ::operator delete(p, a); }

void operator delete(void *p, loia::usize, std::align_val_t a) noexcept { ::operator delete(p, a); }

void operator delete[](void *p, loia::usize, std::align_val_t a) noexcept { ::operator delete(p, a); }

void *operator new(loia::usize n, const std::nothrow_t &) noexcept {
    Metrics::count(Metrics::OP_NEW);
    return ::malloc(n ? n : 1);
}

void *operator new[](loia::usize n, const std::nothrow_t &tag) noexcept { return ::operator new(n, tag); }

void operator delete(void *p, const std::nothrow_t &) noexcept { ::operator delete(p); }

void operator delete[](void *p, const std::nothrow_t &) noexcept { ::operator delete(p); }

void *operator new(loia::usize n, std::align_val_t a, const std::nothrow_t &) noexcept {
    Metrics::count(Metrics::OP_NEW);
    Metrics::count(Metrics::OP_ALIGNED_NEW);
    return _aligned_malloc(n ? n : 1, static_cast<loia::usize>(a));
}

void *operator new[](loia::usize n, std::align_val_t a, const std::nothrow_t &tag) noexcept { return ::operator new(n, a, tag); }

void operator delete(void *p, std::align_val_t a, const std::nothrow_t &) noexcept { ::operator delete(p, a); }

void operator delete[](void *p, std::align_val_t a, const std::nothrow_t &) noexcept { ::operator delete(p, a); }
